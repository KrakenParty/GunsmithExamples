// Copyright Kraken Party Limited. All Rights Reserved.

#include "GunsmithMotionRecorder.h"

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)

#include "Camera/PlayerCameraManager.h"
#include "Character/GSSkeletalMeshComponent.h"
#include "Debug/GSDeterminismLog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void FGunsmithMotionRecorder::Reset()
{
	Tracks.Reset();
}

void FGunsmithMotionRecorder::RecordFrame(const UWorld* World)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	
	const FString Net = FGSDeterminismLog::GetNetName(World);
	const double Time = World->GetTimeSeconds();
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		const APlayerController* Controller = Cast<APlayerController>(It->GetController());
		RecordPawn(Net, *It, Controller && Controller->IsLocalController(), Time);
	}
}

void FGunsmithMotionRecorder::RecordPawn(const FString& Net, const APawn* Pawn, bool bLocal, double Time)
{
	const UGSSkeletalMeshComponent* Mesh = Pawn->FindComponentByClass<UGSSkeletalMeshComponent>();
	if (!Mesh)
	{
		return;
	}
	
	const FString Actor = Pawn->GetName();
	AddSample(Net, Actor, TEXT("Body"), bLocal, Time, Pawn->GetActorLocation());
	AddSample(Net, Actor, TEXT("Mesh"), bLocal, Time, Mesh->GetComponentLocation());
	AddSample(Net, Actor, RotationPart, bLocal, Time, UnwindRotation(Mesh->GetComponentRotation(), Tracks.Find(Net + Actor + RotationPart)));
	
	static const FName PoseBones[] = { TEXT("pelvis"), TEXT("head"), TEXT("hand_r") };
	for (const FName& Bone : PoseBones)
	{
		if (Mesh->GetBoneIndex(Bone) != INDEX_NONE)
		{
			AddSample(Net, Actor, *FString::Printf(TEXT("Pose.%s"), *Bone.ToString()), bLocal, Time, Mesh->GetSocketTransform(Bone, RTS_Component).GetLocation());
		}
	}
	
	const APlayerController* Controller = bLocal ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (const APlayerCameraManager* CameraManager = Controller ? Controller->PlayerCameraManager : nullptr)
	{
		const FTransform View(CameraManager->GetCameraRotation(), CameraManager->GetCameraLocation());
		AddSample(Net, Actor, TEXT("View"), bLocal, Time, View.GetLocation());
		AddSample(Net, Actor, ViewRotationPart, bLocal, Time, UnwindRotation(CameraManager->GetCameraRotation(), Tracks.Find(Net + Actor + ViewRotationPart)));
		AddSample(Net, Actor, TEXT("OnScreen"), bLocal, Time, View.InverseTransformPosition(Mesh->GetSocketLocation(PoseBones[1])));
	}
}

void FGunsmithMotionRecorder::AddSample(const FString& Net, const FString& Actor, const TCHAR* Part, bool bLocal, double Time, const FVector& Value)
{
	FGunsmithMotionTrack& Track = Tracks.FindOrAdd(Net + Actor + Part);
	if (Track.Samples.IsEmpty())
	{
		Track.Net = Net;
		Track.Actor = Actor;
		Track.Part = Part;
	}
	else if (Time <= Track.Samples.Last().Time)
	{
		return;
	}
	
	Track.bLocal |= bLocal;
	Track.Samples.Add({ Time, Value });
}

FVector FGunsmithMotionRecorder::UnwindRotation(const FRotator& Rotation, const FGunsmithMotionTrack* Track)
{
	const FVector Previous = Track && !Track->Samples.IsEmpty() ? Track->Samples.Last().Value : FVector::ZeroVector;
	return Previous + FVector(FMath::FindDeltaAngleDegrees(Previous.X, Rotation.Pitch), FMath::FindDeltaAngleDegrees(Previous.Y, Rotation.Yaw), 0.0);
}

TArray<double> FGunsmithMotionRecorder::GetJumps(const FGunsmithMotionTrack& Track)
{
	TArray<double> Jumps;
	Jumps.SetNumZeroed(Track.Samples.Num());
	for (int32 i = 1; i < Track.Samples.Num() - 1; i++)
	{
		const FGunsmithMotionSample& Previous = Track.Samples[i - 1];
		const FGunsmithMotionSample& Next = Track.Samples[i + 1];
		const double Alpha = (Track.Samples[i].Time - Previous.Time) / (Next.Time - Previous.Time);
		Jumps[i] = FVector::Distance(Track.Samples[i].Value, FMath::Lerp(Previous.Value, Next.Value, Alpha));
	}
	
	return Jumps;
}

TArray<FGunsmithMotionSummary> FGunsmithMotionRecorder::Summarize(float MaxPositionJump, float MaxRotationJump, const TMap<FString, TMap<FString, FString>>& ActorNames) const
{
	TArray<FGunsmithMotionSummary> Summaries;
	for (const TPair<FString, FGunsmithMotionTrack>& Pair : Tracks)
	{
		const FGunsmithMotionTrack& Track = Pair.Value;
		if (Track.Samples.Num() < 3)
		{
			continue;
		}
		
		FGunsmithMotionSummary& Summary = Summaries.AddDefaulted_GetRef();
		Summary.Net = Track.Net;
		Summary.Actor = GetActorName(Track, ActorNames);
		Summary.Part = Track.Part;
		Summary.bLocal = Track.bLocal;
		Summary.Frames = Track.Samples.Num();
		
		TArray<double> Jumps = GetJumps(Track);
		const double MaxJump = IsRotation(Track.Part) ? MaxRotationJump : MaxPositionJump;
		for (int32 i = 0; i < Jumps.Num(); i++)
		{
			Summary.Jumps += Jumps[i] > MaxJump ? 1 : 0;
			if (Jumps[i] > Summary.Largest)
			{
				Summary.Largest = static_cast<float>(Jumps[i]);
				Summary.LargestTime = static_cast<float>(Track.Samples[i].Time);
			}
		}
		
		Jumps.Sort();
		Summary.Median = static_cast<float>(Jumps[Jumps.Num() / 2]);
		Summary.Percentile95 = static_cast<float>(Jumps[Jumps.Num() * 95 / 100]);
	}
	
	Summaries.Sort([](const FGunsmithMotionSummary& A, const FGunsmithMotionSummary& B)
	{
		if (A.Net != B.Net)
		{
			return A.Net < B.Net;
		}
		
		if (A.bLocal != B.bLocal)
		{
			return A.bLocal;
		}
		
		return A.Actor != B.Actor ? A.Actor < B.Actor : A.Part < B.Part;
	});
	return Summaries;
}

void FGunsmithMotionRecorder::WriteSamples(const FString& Directory, const TMap<FString, TMap<FString, FString>>& ActorNames) const
{
	FString Text = TEXT("Net,Actor,Local,Part,Time,X,Y,Z,Jump\n");
	for (const TPair<FString, FGunsmithMotionTrack>& Pair : Tracks)
	{
		const FGunsmithMotionTrack& Track = Pair.Value;
		const FString& Actor = GetActorName(Track, ActorNames);
		const TArray<double> Jumps = GetJumps(Track);
		for (int32 i = 0; i < Track.Samples.Num(); i++)
		{
			const FGunsmithMotionSample& Sample = Track.Samples[i];
			Text += FString::Printf(TEXT("%s,%s,%d,%s,%.5f,%.4f,%.4f,%.4f,%.4f\n"), *Track.Net, *Actor, Track.bLocal ? 1 : 0, *Track.Part, Sample.Time, Sample.Value.X, Sample.Value.Y, Sample.Value.Z, Jumps[i]);
		}
	}
	
	FFileHelper::SaveStringToFile(Text, *FPaths::Combine(Directory, TEXT("Motion.csv")));
}

const FString& FGunsmithMotionRecorder::GetActorName(const FGunsmithMotionTrack& Track, const TMap<FString, TMap<FString, FString>>& ActorNames)
{
	const TMap<FString, FString>* Names = ActorNames.Find(Track.Net);
	const FString* Name = Names ? Names->Find(Track.Actor) : nullptr;
	return Name ? *Name : Track.Actor;
}

bool FGunsmithMotionRecorder::IsRotation(const FString& Part)
{
	return Part == RotationPart || Part == ViewRotationPart;
}

#endif