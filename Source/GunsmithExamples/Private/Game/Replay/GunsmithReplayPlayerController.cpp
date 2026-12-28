// Copyright Kraken Party Limited. All Rights Reserved.

#include "Game/Replay/GunsmithReplayPlayerController.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Game/Replay/GunsmithReplayGameMode.h"
#include "Game/Replay/GunsmithReplayPawn.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Replay/GSReplayPlayerSubsystem.h"
#include "UnrealClient.h"
#include "UI/Replay/SGunsmithReplayList.h"
#include "UI/Replay/SGunsmithReplayTimeline.h"

static FAutoConsoleCommandWithWorldAndArgs FCmdGunsmithReplayPlay
(
	TEXT("Gunsmith.Replay.Play"),
	TEXT("Plays a saved replay. Plays the newest one if there isn't a name"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& InParams, UWorld* InWorld)
	{
		const TArray<FString> Names = InParams.IsEmpty() ? FGSReplayData::GetSavedReplays() : InParams;
		if (InWorld && !Names.IsEmpty())
		{
			AGunsmithReplayPlayerController::OpenReplay(InWorld, Names[0]);
		}
	})
);

static FAutoConsoleCommandWithWorldAndArgs FCmdGunsmithReplayScreenshots
(
	TEXT("Gunsmith.Replay.Screenshots"),
	TEXT("Saves a screenshot of the open replay at each of these times in seconds"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& InParams, UWorld* InWorld)
	{
		AGunsmithReplayPlayerController* Controller = InWorld ? Cast<AGunsmithReplayPlayerController>(InWorld->GetFirstPlayerController()) : nullptr;
		if (Controller)
		{
			TArray<float> Times;
			Algo::Transform(InParams, Times, [](const FString& Param) { return FCString::Atof(*Param); });
			Controller->TakeScreenshots(Times);
		}
	})
);

AGunsmithReplayPlayerController::AGunsmithReplayPlayerController()
{
	bShowMouseCursor = true;
	bAutoManageActiveCameraTarget = true;
}

void AGunsmithReplayPlayerController::BeginPlay()
{
	Super::BeginPlay();
	
	if (GetPawn())
	{
		ViewLocation = GetPawn()->GetActorLocation();
		ViewRotation = GetPawn()->GetActorRotation();
	}
	
	SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
	
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (IsLocalController() && Viewport)
	{
		SAssignNew(Timeline, SGunsmithReplayTimeline).Controller(this);
		Viewport->AddViewportWidgetContent(Timeline.ToSharedRef(), 10);
	}
	
	if (const UGSReplayPlayerSubsystem* Replay = GetWorld()->GetSubsystem<UGSReplayPlayerSubsystem>())
	{
		LoadCameraKeys(*Replay);
	}
}

void AGunsmithReplayPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (Viewport && Timeline)
	{
		Viewport->RemoveViewportWidgetContent(Timeline.ToSharedRef());
	}
	
	Timeline.Reset();
	SGunsmithReplayList::Close(this);
	
	Super::EndPlay(EndPlayReason);
}

bool AGunsmithReplayPlayerController::OpenReplay(const UObject* WorldContextObject, const FString& Name)
{
	return UGSReplayPlayerSubsystem::OpenReplay(WorldContextObject, Name, AGunsmithReplayGameMode::StaticClass());
}

void AGunsmithReplayPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	
	UGSReplayPlayerSubsystem* Replay = GetWorld()->GetSubsystem<UGSReplayPlayerSubsystem>();
	if (!Replay || !Replay->GetData())
	{
		return;
	}
	
	// The world runs at the replay's speed, but the camera doesn't
	const float RealDeltaTime = FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f);
	UpdatePlayback(*Replay);
	UpdateCameraKeys(*Replay);
	UpdateCamera(*Replay, RealDeltaTime);
	UpdateScreenshots(*Replay);
}

void AGunsmithReplayPlayerController::TakeScreenshots(const TArray<float>& Times)
{
	ScreenshotTimes = Times;
	SettleFramesLeft = 0;
}

void AGunsmithReplayPlayerController::UpdateScreenshots(UGSReplayPlayerSubsystem& Replay)
{
	if (ScreenshotTimes.IsEmpty())
	{
		return;
	}
	
	// Lighting and antialiasing need a while to settle after a jump
	constexpr int32 FramesToSettle = 60;
	if (SettleFramesLeft == 0)
	{
		CameraMode = CameraKeys.IsEmpty() ? CameraMode : EGunsmithReplayCameraMode::Path;
		Replay.SetPaused(true);
		Replay.Seek(ScreenshotTimes[0]);
		SettleFramesLeft = FramesToSettle;
		if (Timeline)
		{
			Timeline->SetVisibility(EVisibility::Collapsed);
		}
		
		return;
	}
	
	if (--SettleFramesLeft > 0)
	{
		return;
	}
	
	const FString FileName = FPaths::ScreenShotDir() / FString::Printf(TEXT("%s_%.2f.png"), *Replay.GetReplayName(), ScreenshotTimes[0]);
	FScreenshotRequest::RequestScreenshot(FileName, false, false);
	ScreenshotTimes.RemoveAt(0);
}

void AGunsmithReplayPlayerController::UpdatePlayback(UGSReplayPlayerSubsystem& Replay)
{
	if (WasInputKeyJustPressed(EKeys::SpaceBar))
	{
		Replay.SetPaused(!Replay.IsPaused());
	}
	
	if (WasInputKeyJustPressed(EKeys::Left))
	{
		Replay.Seek(Replay.GetTime() - 5.0f);
	}
	else if (WasInputKeyJustPressed(EKeys::Right))
	{
		Replay.Seek(Replay.GetTime() + 5.0f);
	}
	
	if (WasInputKeyJustPressed(EKeys::Comma))
	{
		Replay.StepFrames(-1);
	}
	else if (WasInputKeyJustPressed(EKeys::Period))
	{
		Replay.StepFrames(1);
	}
	
	const TArray<float> Speeds = {0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f};
	if (WasInputKeyJustPressed(EKeys::Up))
	{
		const int32 Index = Algo::UpperBound(Speeds, Replay.GetSpeed());
		Replay.SetSpeed(Speeds[FMath::Min(Index, Speeds.Num() - 1)]);
	}
	else if (WasInputKeyJustPressed(EKeys::Down))
	{
		const int32 Index = Algo::LowerBound(Speeds, Replay.GetSpeed()) - 1;
		Replay.SetSpeed(Speeds[FMath::Max(Index, 0)]);
	}
	
	if (WasInputKeyJustPressed(EKeys::M))
	{
		Replay.AddMarker(FString());
	}
	
	const TArray<FGSReplayMarker>& Markers = Replay.GetData()->Markers;
	if (WasInputKeyJustPressed(EKeys::RightBracket))
	{
		const FGSReplayMarker* Next = Markers.FindByPredicate([&Replay](const FGSReplayMarker& Marker) { return Marker.Time > Replay.GetTime() + 0.05f; });
		Replay.Seek(Next ? Next->Time : Replay.GetData()->GetDuration());
	}
	else if (WasInputKeyJustPressed(EKeys::LeftBracket))
	{
		// While playing, pressing it twice has to be able to get past a marker
		const float Tolerance = Replay.IsPaused() ? 0.05f : 0.5f;
		const int32 PreviousIndex = Markers.FindLastByPredicate([&Replay, Tolerance](const FGSReplayMarker& Marker) { return Marker.Time < Replay.GetTime() - Tolerance; });
		Replay.Seek(PreviousIndex != INDEX_NONE ? Markers[PreviousIndex].Time : 0.0f);
	}
	
	float LoopStart = 0.0f;
	float LoopEnd = 0.0f;
	const bool bIsLooping = Replay.GetLoop(LoopStart, LoopEnd);
	if (WasInputKeyJustPressed(EKeys::I))
	{
		Replay.SetLoop(Replay.GetTime(), bIsLooping && LoopEnd > Replay.GetTime() ? LoopEnd : Replay.GetData()->GetDuration());
	}
	else if (WasInputKeyJustPressed(EKeys::O))
	{
		Replay.SetLoop(LoopStart < Replay.GetTime() ? LoopStart : 0.0f, Replay.GetTime());
	}
	else if (WasInputKeyJustPressed(EKeys::BackSpace))
	{
		Replay.SetLoop(0.0f, 0.0f);
	}
	
	if (WasInputKeyJustPressed(EKeys::H) && Timeline)
	{
		Timeline->SetVisibility(Timeline->GetVisibility() == EVisibility::Collapsed ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	}
	
	if (WasInputKeyJustPressed(EKeys::L))
	{
		SGunsmithReplayList::Toggle(this);
	}
}

void AGunsmithReplayPlayerController::UpdateCamera(const UGSReplayPlayerSubsystem& Replay, float DeltaTime)
{
	const TArray<FKey> PlayerKeys = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
	for (int32 Index = 0; Index < PlayerKeys.Num(); Index++)
	{
		if (WasInputKeyJustPressed(PlayerKeys[Index]) && Replay.GetData()->Players.IsValidIndex(Index))
		{
			CameraMode = EGunsmithReplayCameraMode::Follow;
			FollowedPlayerIndex = Index;
		}
	}
	
	if (WasInputKeyJustPressed(EKeys::F))
	{
		CameraMode = EGunsmithReplayCameraMode::Free;
	}
	else if (WasInputKeyJustPressed(EKeys::P) && !CameraKeys.IsEmpty())
	{
		CameraMode = CameraMode == EGunsmithReplayCameraMode::Path ? EGunsmithReplayCameraMode::Free : EGunsmithReplayCameraMode::Path;
	}
	
	if (!bHasFramedFirstPlayer)
	{
		FrameFirstPlayer(Replay);
	}
	
	const bool bIsLooking = IsInputKeyDown(EKeys::RightMouseButton) && CameraMode == EGunsmithReplayCameraMode::Free;
	SetCursorHidden(bIsLooking);
	
	const float Wheel = (WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1.0f : 0.0f) - (WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1.0f : 0.0f);
	if (bIsLooking)
	{
		MoveSpeed = FMath::Clamp(MoveSpeed * FMath::Pow(1.25f, Wheel), 50.0f, 6000.0f);
	}
	else if (CameraMode == EGunsmithReplayCameraMode::Follow)
	{
		FollowDistance = FMath::Clamp(FollowDistance - Wheel * 40.0f, 0.0f, 1200.0f);
	}
	else
	{
		FieldOfView = FMath::Clamp(FieldOfView - Wheel * 3.0f, 10.0f, 120.0f);
	}
	
	float ViewFieldOfView = FieldOfView;
	FGunsmithReplayCameraKey PathView;
	if (CameraMode == EGunsmithReplayCameraMode::Path && GetPathView(Replay.GetTime(), PathView))
	{
		ViewLocation = PathView.Location;
		ViewRotation = PathView.Rotation;
		ViewFieldOfView = PathView.FieldOfView;
	}
	else if (CameraMode == EGunsmithReplayCameraMode::Follow)
	{
		// Stays where the player died until they respawn
		GetFollowView(Replay, ViewLocation, ViewRotation);
	}
	else if (CameraMode == EGunsmithReplayCameraMode::Free)
	{
		UpdateFreeCamera(DeltaTime);
	}
	
	if (AGunsmithReplayPawn* ReplayPawn = Cast<AGunsmithReplayPawn>(GetPawn()))
	{
		ReplayPawn->SetView(ViewLocation, ViewRotation, ViewFieldOfView);
		SetControlRotation(ViewRotation);
	}
}

void AGunsmithReplayPlayerController::UpdateFreeCamera(float DeltaTime)
{
	if (IsInputKeyDown(EKeys::RightMouseButton))
	{
		float MouseX = 0.0f;
		float MouseY = 0.0f;
		GetInputMouseDelta(MouseX, MouseY);
		
		// Zoomed-in cameras need finer control
		const float Sensitivity = 2.0f * FieldOfView / 80.0f;
		ViewRotation.Yaw += MouseX * Sensitivity;
		ViewRotation.Pitch = FMath::Clamp(ViewRotation.Pitch + MouseY * Sensitivity, -89.0f, 89.0f);
		ViewRotation.Roll = 0.0f;
	}
	
	FVector Direction = FVector::ZeroVector;
	Direction.X = (IsInputKeyDown(EKeys::W) ? 1.0f : 0.0f) - (IsInputKeyDown(EKeys::S) ? 1.0f : 0.0f);
	Direction.Y = (IsInputKeyDown(EKeys::D) ? 1.0f : 0.0f) - (IsInputKeyDown(EKeys::A) ? 1.0f : 0.0f);
	const float Up = (IsInputKeyDown(EKeys::E) ? 1.0f : 0.0f) - (IsInputKeyDown(EKeys::Q) ? 1.0f : 0.0f);
	const float SpeedScale = IsInputKeyDown(EKeys::LeftShift) ? 3.0f : IsInputKeyDown(EKeys::LeftControl) ? 0.25f : 1.0f;
	
	const FVector TargetVelocity = (ViewRotation.RotateVector(Direction) + FVector::UpVector * Up).GetClampedToMaxSize(1.0f) * MoveSpeed * SpeedScale;
	CameraVelocity = FMath::VInterpTo(CameraVelocity, TargetVelocity, DeltaTime, 8.0f);
	ViewLocation += CameraVelocity * DeltaTime;
}

void AGunsmithReplayPlayerController::FrameFirstPlayer(const UGSReplayPlayerSubsystem& Replay)
{
	FVector Location;
	FRotator Aim;
	if (!Replay.GetPlayerView(0, Location, Aim))
	{
		return;
	}
	
	bHasFramedFirstPlayer = true;
	const FRotator YawRotation = FRotator(0.0f, Aim.Yaw, 0.0f);
	ViewLocation = Location + YawRotation.RotateVector(FVector(-500.0f, 0.0f, 150.0f));
	ViewRotation = YawRotation;
}

bool AGunsmithReplayPlayerController::GetFollowView(const UGSReplayPlayerSubsystem& Replay, FVector& OutLocation, FRotator& OutRotation) const
{
	FVector Location;
	FRotator Aim;
	if (!Replay.GetPlayerView(FollowedPlayerIndex, Location, Aim))
	{
		return false;
	}
	
	const FVector EyeOffset = FVector(0.0f, 0.0f, 65.0f);
	const float SideOffset = FMath::Min(FollowDistance * 0.2f, 60.0f);
	OutRotation = Aim;
	OutLocation = Location + EyeOffset + Aim.RotateVector(FVector(-FollowDistance, SideOffset, FollowDistance * 0.05f));
	return true;
}

void AGunsmithReplayPlayerController::UpdateCameraKeys(const UGSReplayPlayerSubsystem& Replay)
{
	const float Time = Replay.GetTime();
	const auto IsAtThisTime = [Time](const FGunsmithReplayCameraKey& Key) { return FMath::Abs(Key.Time - Time) < 0.1f; };
	
	if (WasInputKeyJustPressed(EKeys::C))
	{
		CameraKeys.RemoveAll(IsAtThisTime);
		CameraKeys.Add({Time, ViewLocation, ViewRotation, FieldOfView});
		CameraKeys.Sort([](const FGunsmithReplayCameraKey& A, const FGunsmithReplayCameraKey& B) { return A.Time < B.Time; });
		SaveCameraKeys(Replay);
	}
	else if (WasInputKeyJustPressed(EKeys::Delete))
	{
		// Removes the nearest key, so the timeline doesn't have to be exactly on it
		int32 NearestIndex = INDEX_NONE;
		for (int32 Index = 0; Index < CameraKeys.Num(); Index++)
		{
			if (NearestIndex == INDEX_NONE || FMath::Abs(CameraKeys[Index].Time - Time) < FMath::Abs(CameraKeys[NearestIndex].Time - Time))
			{
				NearestIndex = Index;
			}
		}
		
		if (NearestIndex != INDEX_NONE)
		{
			CameraKeys.RemoveAt(NearestIndex);
			SaveCameraKeys(Replay);
		}
	}
}

bool AGunsmithReplayPlayerController::GetPathView(float Time, FGunsmithReplayCameraKey& OutView) const
{
	if (CameraKeys.IsEmpty())
	{
		return false;
	}
	
	const int32 NextIndex = Algo::UpperBoundBy(CameraKeys, Time, &FGunsmithReplayCameraKey::Time);
	if (NextIndex == 0 || NextIndex == CameraKeys.Num())
	{
		OutView = NextIndex == 0 ? CameraKeys[0] : CameraKeys.Last();
		return true;
	}
	
	const FGunsmithReplayCameraKey& Before = CameraKeys[FMath::Max(NextIndex - 2, 0)];
	const FGunsmithReplayCameraKey& From = CameraKeys[NextIndex - 1];
	const FGunsmithReplayCameraKey& To = CameraKeys[NextIndex];
	const FGunsmithReplayCameraKey& After = CameraKeys[FMath::Min(NextIndex + 1, CameraKeys.Num() - 1)];
	const float Duration = To.Time - From.Time;
	const float Alpha = (Time - From.Time) / Duration;
	
	// The velocity at each key comes from the keys on either side of it, so the camera doesn't stop at every key
	const FVector FromTangent = &Before == &From ? FVector::ZeroVector : (To.Location - Before.Location) / (To.Time - Before.Time) * Duration;
	const FVector ToTangent = &After == &To ? FVector::ZeroVector : (After.Location - From.Location) / (After.Time - From.Time) * Duration;
	OutView.Location = FMath::CubicInterp(From.Location, FromTangent, To.Location, ToTangent, Alpha);
	
	const FQuat FromRotation = From.Rotation.Quaternion();
	const FQuat ToRotation = To.Rotation.Quaternion();
	FQuat FromRotationTangent;
	FQuat ToRotationTangent;
	FQuat::CalcTangents(Before.Rotation.Quaternion(), FromRotation, ToRotation, 0.0f, FromRotationTangent);
	FQuat::CalcTangents(FromRotation, ToRotation, After.Rotation.Quaternion(), 0.0f, ToRotationTangent);
	OutView.Rotation = FQuat::Squad(FromRotation, FromRotationTangent, ToRotation, ToRotationTangent, Alpha).Rotator();
	OutView.Rotation.Roll = 0.0f;
	OutView.FieldOfView = FMath::InterpEaseInOut(From.FieldOfView, To.FieldOfView, Alpha, 2.0f);
	OutView.Time = Time;
	return true;
}

void AGunsmithReplayPlayerController::SetCursorHidden(bool bIsHidden)
{
	if (bShowMouseCursor == bIsHidden)
	{
		bShowMouseCursor = !bIsHidden;
	}
}

void AGunsmithReplayPlayerController::LoadCameraKeys(const UGSReplayPlayerSubsystem& Replay)
{
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *GetCameraFilePath(Replay.GetReplayName()));
	for (const FString& Line : Lines)
	{
		TArray<FString> Values;
		if (Line.ParseIntoArray(Values, TEXT(",")) == 8)
		{
			FGunsmithReplayCameraKey& Key = CameraKeys.AddDefaulted_GetRef();
			Key.Time = FCString::Atof(*Values[0]);
			Key.Location = FVector(FCString::Atod(*Values[1]), FCString::Atod(*Values[2]), FCString::Atod(*Values[3]));
			Key.Rotation = FRotator(FCString::Atod(*Values[4]), FCString::Atod(*Values[5]), FCString::Atod(*Values[6]));
			Key.FieldOfView = FCString::Atof(*Values[7]);
		}
	}
}

void AGunsmithReplayPlayerController::SaveCameraKeys(const UGSReplayPlayerSubsystem& Replay) const
{
	TArray<FString> Lines;
	for (const FGunsmithReplayCameraKey& Key : CameraKeys)
	{
		Lines.Add(FString::Printf(TEXT("%f,%f,%f,%f,%f,%f,%f,%f"), Key.Time, Key.Location.X, Key.Location.Y, Key.Location.Z, Key.Rotation.Pitch, Key.Rotation.Yaw, Key.Rotation.Roll, Key.FieldOfView));
	}
	
	FFileHelper::SaveStringArrayToFile(Lines, *GetCameraFilePath(Replay.GetReplayName()));
}

FString AGunsmithReplayPlayerController::GetCameraFilePath(const FString& ReplayName)
{
	return FPaths::ChangeExtension(FGSReplayData::GetFilePath(ReplayName), TEXT("camera.csv"));
}
