// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "Misc/EngineVersionComparison.h"

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)

#include "CoreMinimal.h"
#include "GunsmithTestTypes.h"

class APawn;
class UWorld;

struct FGunsmithMotionSample
{
	double Time = 0.0;
	FVector Value = FVector::ZeroVector;
};

struct FGunsmithMotionTrack
{
	FString Net;
	FString Actor;
	FString Part;
	bool bLocal = false;
	TArray<FGunsmithMotionSample> Samples;
};

// Records where each client drew every player on each rendered frame, to find movement that isn't smooth
class FGunsmithMotionRecorder
{
public:
	void Reset();
	void RecordFrame(const UWorld* World);
	
	TArray<FGunsmithMotionSummary> Summarize(float MaxPositionJump, float MaxRotationJump, const TMap<FString, TMap<FString, FString>>& ActorNames) const;
	void WriteSamples(const FString& Directory, const TMap<FString, TMap<FString, FString>>& ActorNames) const;
	
private:
	void RecordPawn(const FString& Net, const APawn* Pawn, bool bLocal, double Time);
	void AddSample(const FString& Net, const FString& Actor, const TCHAR* Part, bool bLocal, double Time, const FVector& Value);
	
	static FVector UnwindRotation(const FRotator& Rotation, const FGunsmithMotionTrack* Track);
	static const FString& GetActorName(const FGunsmithMotionTrack& Track, const TMap<FString, TMap<FString, FString>>& ActorNames);
	static bool IsRotation(const FString& Part);
	
	// See FGunsmithMotionSummary
	static TArray<double> GetJumps(const FGunsmithMotionTrack& Track);
	
	static constexpr const TCHAR* RotationPart = TEXT("Rotation");
	static constexpr const TCHAR* ViewRotationPart = TEXT("ViewRotation");
	
	TMap<FString, FGunsmithMotionTrack> Tracks;
};

#endif