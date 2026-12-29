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
			FollowPlayer(Index);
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
	
	const bool bIsLooking = IsInputKeyDown(EKeys::RightMouseButton) && CameraMode != EGunsmithReplayCameraMode::Path;
	SetCursorHidden(bIsLooking);
	
	const float Wheel = (WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1.0f : 0.0f) - (WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1.0f : 0.0f);
	if (bIsLooking && CameraMode == EGunsmithReplayCameraMode::Free)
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
		UpdateFollowCamera(Replay, DeltaTime);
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
		const FVector2D LookInput = GetLookInput();
		ViewRotation.Yaw += LookInput.Y;
		ViewRotation.Pitch = FMath::Clamp(ViewRotation.Pitch + LookInput.X, -89.0, 89.0);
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

FVector2D AGunsmithReplayPlayerController::GetLookInput() const
{
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	GetInputMouseDelta(MouseX, MouseY);
	
	// Zoomed-in cameras need finer control
	return FVector2D(MouseY, MouseX) * 2.0 * FieldOfView / 80.0;
}

void AGunsmithReplayPlayerController::FollowPlayer(int32 PlayerIndex)
{
	const bool bIsAlreadyFollowed = CameraMode == EGunsmithReplayCameraMode::Follow && FollowedPlayerIndex == PlayerIndex;
	CameraMode = EGunsmithReplayCameraMode::Follow;
	FollowedPlayerIndex = PlayerIndex;
	
	bIsOrbiting = false;
	OrbitRate = FVector2D::ZeroVector;
	
	// Choosing the same player again eases back behind them. Anything else is a cut
	if (!bIsAlreadyFollowed)
	{
		OrbitOffsetFromAim = FVector2D::ZeroVector;
		OrbitAlpha = 0.0f;
		OrbitAlphaRate = 0.0f;
	}
}

void AGunsmithReplayPlayerController::UpdateOrbit(const FRotator& Aim, float DeltaTime)
{
	const FVector2D AimAngles = FVector2D(FRotator::NormalizeAxis(Aim.Pitch), Aim.Yaw);
	const FVector2D LookInput = IsInputKeyDown(EKeys::RightMouseButton) ? GetLookInput() : FVector2D::ZeroVector;
	if (!bIsOrbiting && !LookInput.IsZero())
	{
		bIsOrbiting = true;
		OrbitAngles = AimAngles + OrbitOffsetFromAim;
		OrbitTarget = OrbitAngles;
		OrbitRate = FVector2D::ZeroVector;
	}
	
	constexpr float DragSmoothing = 0.12f;
	constexpr float ReturnSmoothing = 0.3f;
	if (bIsOrbiting)
	{
		// Stops the camera from going below the player's feet
		constexpr double MaxDrop = 140.0;
		const double MaxPitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Min(MaxDrop / FMath::Max(FollowDistance, 1.0f), 1.0)));
		OrbitTarget += LookInput;
		OrbitTarget.X = FMath::Clamp(OrbitTarget.X, -80.0, FMath::Min(MaxPitch, 80.0));
		
		FMath::CriticallyDampedSmoothing(OrbitAngles, OrbitRate, OrbitTarget, FVector2D::ZeroVector, DeltaTime, DragSmoothing);
		OrbitOffsetFromAim = OrbitAngles - AimAngles;
		OrbitOffsetFromAim.Y = FRotator::NormalizeAxis(OrbitOffsetFromAim.Y);
	}
	else
	{
		FMath::CriticallyDampedSmoothing(OrbitOffsetFromAim, OrbitRate, FVector2D::ZeroVector, FVector2D::ZeroVector, DeltaTime, ReturnSmoothing);
	}
	
	FMath::CriticallyDampedSmoothing(OrbitAlpha, OrbitAlphaRate, bIsOrbiting ? 1.0f : 0.0f, 0.0f, DeltaTime, ReturnSmoothing);
}

void AGunsmithReplayPlayerController::UpdateFollowCamera(const UGSReplayPlayerSubsystem& Replay, float DeltaTime)
{
	FVector Location;
	FRotator Aim;
	if (!Replay.GetPlayerView(FollowedPlayerIndex, Location, Aim))
	{
		return;
	}
	
	if (FollowOffsetsPlayerIndex != FollowedPlayerIndex)
	{
		FollowOffsetsPlayerIndex = FollowedPlayerIndex;
		BuildFollowOffsets(*Replay.GetData());
	}
	
	const TArray<FGSReplayPlayerKey>& Keys = Replay.GetData()->Players[FollowedPlayerIndex].Keys;
	const float Frame = Replay.GetFrame();
	const int32 KeyIndex = FGSReplayTrack::FindKey(Keys, FMath::FloorToInt32(Frame));
	const int32 NextKeyIndex = Keys.IsValidIndex(KeyIndex + 1) && Keys[KeyIndex + 1].Frame == Keys[KeyIndex].Frame + 1 ? KeyIndex + 1 : KeyIndex;
	
	// The camera has to stay inside the player's head in first person
	const float OffsetScale = FMath::Min(FollowDistance / GetDefault<ThisClass>()->FollowDistance, 1.0f);
	Location += FMath::Lerp(FollowOffsets[KeyIndex], FollowOffsets[NextKeyIndex], FMath::Frac(Frame)) * OffsetScale;
	
	const FVector EyeOffset = FVector(0.0f, 0.0f, 65.0f);
	UpdateOrbit(Aim, DeltaTime);
	
	// Orbits around the player instead of their shoulder
	const float SideOffset = FMath::Min(FollowDistance * 0.3f, 60.0f) * (1.0f - OrbitAlpha);
	ViewRotation = Aim + FRotator(OrbitOffsetFromAim.X, OrbitOffsetFromAim.Y, 0.0);
	ViewRotation.Pitch = FMath::Clamp(FRotator::NormalizeAxis(ViewRotation.Pitch), -90.0, 90.0);
	ViewLocation = Location + EyeOffset + ViewRotation.RotateVector(FVector(-FollowDistance, SideOffset, FollowDistance * 0.05f));
}

void AGunsmithReplayPlayerController::BuildFollowOffsets(const FGSReplayData& Data)
{
	const TArray<FGSReplayPlayerKey>& Keys = Data.Players[FollowedPlayerIndex].Keys;
	FollowOffsets.Init(FVector::ZeroVector, Keys.Num());
	
	int32 FirstKey = 0;
	for (int32 KeyIndex = 1; KeyIndex <= Keys.Num(); KeyIndex++)
	{
		// The camera shouldn't slide between where a player died and respawned
		constexpr double MaxDistance = 300.0;
		const bool bIsConnected = KeyIndex < Keys.Num() && Keys[KeyIndex].Frame == Keys[KeyIndex - 1].Frame + 1
			&& FVector::Dist(Keys[KeyIndex].Location, Keys[KeyIndex - 1].Location) < MaxDistance;
		if (!bIsConnected)
		{
			SmoothFollowedKeys(Data, FirstKey, KeyIndex - FirstKey);
			FirstKey = KeyIndex;
		}
	}
}

void AGunsmithReplayPlayerController::SmoothFollowedKeys(const FGSReplayData& Data, int32 FirstKey, int32 NumKeys)
{
	const TConstArrayView<FGSReplayPlayerKey> Keys = MakeArrayView(Data.Players[FollowedPlayerIndex].Keys).Slice(FirstKey, NumKeys);
	TArray<double> Times;
	TArray<double> Heights;
	for (const FGSReplayPlayerKey& Key : Keys)
	{
		Times.Add(Data.FrameTimes[Key.Frame]);
		Heights.Add(Key.Location.Z);
	}
	
	// Walking over debris moves players up and down suddenly. Only that part of their height is smoothed, so jumps and launches are still followed exactly
	const TBitArray<> InAir = FindKeysInAir(Times, Heights, GetWorld()->GetGravityZ());
	TArray<double> StepHeights;
	StepHeights.SetNumZeroed(NumKeys);
	for (int32 Index = 1; Index < NumKeys; Index++)
	{
		StepHeights[Index] = StepHeights[Index - 1] + (InAir[Index] ? 0.0 : Heights[Index] - Heights[Index - 1]);
	}
	
	constexpr double StepSmoothing = 0.09;
	const TArray<double> SmoothedStepHeights = SmoothValues(Times, StepHeights, StepSmoothing);
	
	// Softens landings, sudden stops and small corrections
	constexpr double Softening = 0.045;
	for (int32 Axis = 0; Axis < 3; Axis++)
	{
		TArray<double> Values;
		for (int32 Index = 0; Index < NumKeys; Index++)
		{
			Values.Add(Keys[Index].Location[Axis] + (Axis == 2 ? SmoothedStepHeights[Index] - StepHeights[Index] : 0.0));
		}
		
		const TArray<double> SmoothedValues = SmoothValues(Times, Values, Softening);
		for (int32 Index = 0; Index < NumKeys; Index++)
		{
			FollowOffsets[FirstKey + Index][Axis] = SmoothedValues[Index] - Keys[Index].Location[Axis];
		}
	}
}

TBitArray<> AGunsmithReplayPlayerController::FindKeysInAir(const TArray<double>& Times, const TArray<double>& Heights, double Gravity)
{
	constexpr double WindowLength = 0.12;
	constexpr int32 MinWindowKeys = 5;
	constexpr double MaxError = 1.0;
	constexpr double MinTimeInAir = 0.2;
	
	// Players are in the air wherever their height follows a curve that gravity would cause
	TBitArray<> InAir(false, Times.Num());
	for (int32 First = 0; First + MinWindowKeys <= Times.Num(); First++)
	{
		int32 Num = MinWindowKeys;
		while (First + Num < Times.Num() && Times[First + Num] <= Times[First] + WindowLength)
		{
			Num++;
		}
		
		double AverageTime = 0.0;
		double AverageHeight = 0.0;
		for (int32 Index = First; Index < First + Num; Index++)
		{
			AverageTime += Times[Index] / Num;
			AverageHeight += Heights[Index] / Num;
		}
		
		// Least squares fit of Height = AverageHeight + Slope * T + Curve * (T^2 - Skew * T - Spread)
		double SumT2 = 0.0;
		double SumT3 = 0.0;
		double SumHeightT = 0.0;
		for (int32 Index = First; Index < First + Num; Index++)
		{
			const double T = Times[Index] - AverageTime;
			SumT2 += T * T;
			SumT3 += T * T * T;
			SumHeightT += Heights[Index] * T;
		}
		
		if (SumT2 <= 0.0)
		{
			continue;
		}
		
		const double Slope = SumHeightT / SumT2;
		const double Skew = SumT3 / SumT2;
		const double Spread = SumT2 / Num;
		const auto GetBend = [=](double T) { return T * T - Skew * T - Spread; };
		double SumBend2 = 0.0;
		double SumHeightBend = 0.0;
		for (int32 Index = First; Index < First + Num; Index++)
		{
			const double Bend = GetBend(Times[Index] - AverageTime);
			SumBend2 += Bend * Bend;
			SumHeightBend += Heights[Index] * Bend;
		}
		
		const double Curve = SumBend2 > 0.0 ? SumHeightBend / SumBend2 : 0.0;
		const double Acceleration = Curve * 2.0;
		bool bIsFalling = Acceleration < Gravity * 0.5 && Acceleration > Gravity * 1.5;
		for (int32 Index = First; Index < First + Num && bIsFalling; Index++)
		{
			const double T = Times[Index] - AverageTime;
			bIsFalling = FMath::Abs(AverageHeight + Slope * T + Curve * GetBend(T) - Heights[Index]) < MaxError;
		}
		
		if (bIsFalling)
		{
			InAir.SetRange(First, Num, true);
		}
	}
	
	// Dropping from one stone to the next is part of walking over them
	for (int32 First = InAir.Find(true); First != INDEX_NONE;)
	{
		int32 Last = First;
		while (Last + 1 < InAir.Num() && InAir[Last + 1])
		{
			Last++;
		}
		
		if (Times[Last] - Times[First] < MinTimeInAir)
		{
			InAir.SetRange(First, Last - First + 1, false);
		}
		
		First = Last + 1 < InAir.Num() ? InAir.FindFrom(true, Last + 1) : INDEX_NONE;
	}
	
	return InAir;
}

TArray<double> AGunsmithReplayPlayerController::SmoothValues(const TArray<double>& Times, const TArray<double>& Values, double Length)
{
	// Averages what happens before and after each value, so the result doesn't trail behind
	constexpr double RangeInLengths = 2.5;
	TArray<double> Smoothed = Values;
	int32 First = 0;
	for (int32 Index = 0; Index < Values.Num(); Index++)
	{
		// Narrows towards the ends to start and finish exactly on the original values
		const double Range = FMath::Min3(Length * RangeInLengths, Times[Index] - Times[0], Times.Last() - Times[Index]);
		if (Range <= UE_KINDA_SMALL_NUMBER)
		{
			continue;
		}
		
		while (Times[First] < Times[Index] - Length * RangeInLengths)
		{
			First++;
		}
		
		double Total = 0.0;
		double TotalWeight = 0.0;
		for (int32 Other = First; Other < Values.Num() && Times[Other] <= Times[Index] + Range; Other++)
		{
			const double Distance = (Times[Other] - Times[Index]) / Range;
			if (Distance >= -1.0)
			{
				// Longer frames count for more, or the average would shift whenever the frame rate changed
				const double FrameLength = Times[FMath::Min(Other + 1, Times.Num() - 1)] - Times[FMath::Max(Other - 1, 0)];
				const double Weight = FrameLength * FMath::Exp(-0.5 * FMath::Square(Distance * RangeInLengths));
				Total += Values[Other] * Weight;
				TotalWeight += Weight;
			}
		}
		
		Smoothed[Index] = Total / TotalWeight;
	}
	
	return Smoothed;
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
