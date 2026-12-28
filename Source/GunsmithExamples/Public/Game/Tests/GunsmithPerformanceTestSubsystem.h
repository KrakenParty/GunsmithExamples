// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GunsmithPerformanceTestSubsystem.generated.h"

class AGunsmithMoverCharacter;

// Totals for every connection of this machine
struct FGunsmithNetworkTotals
{
	int32 Connections = 0;
	int64 BytesSent = 0;
	int64 BytesReceived = 0;
	int64 PacketsSent = 0;
	int64 PacketsLost = 0;
	int32 BytesPerSecondLimit = 0;
};

/*
 *	Measures how long frames take and how much is sent with lots of moving characters, so that packaged builds can be profiled. Use Tools/Local/RunPerformanceTest.ps1 to start it.
 *	Runs when -GunsmithPerfTest=Name is on the command line of the server and each client, then saves a report and quits
 */
UCLASS()
class GUNSMITHEXAMPLES_API UGunsmithPerformanceTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// UTickableWorldSubsystem Begin
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldComponentsUpdated(UWorld& World) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	// UTickableWorldSubsystem End
	
	// Spawns AI characters that walk left and right in front of the first player. Returns how many were spawned
	static int32 SpawnBots(UWorld* World, int32 NumToSpawn);

private:
	static constexpr int32 NumBotsPerRow = 10;
	static constexpr float BotSpacing = 200.0f;
	// How long to wait for every character to spawn, or for clients to leave the server at the end
	static constexpr double TimeoutSeconds = 60.0;
	
	void RecordFrame();
	void SaveReport() const;
	void FindMovingCharacters();
	// Saves the frame that each character is shown at and where it is, so that what clients see can be compared to the server. Only used with -PerfPositions
	void RecordPositions();
	// Makes the local player shoot at actors with a class name that starts with -PerfShootAt=
	void ShootAtTargets();
	void FindShootTargets();
	int32 CountCharacters() const;
	int32 CountPlayersWithPawns() const;
	int32 GetSimulationFrame() const;
	FGunsmithNetworkTotals GetNetworkTotals() const;
	
	FString TestName;
	FString Positions;
	FString ShootTargetClassPrefix;
	TArray<TWeakObjectPtr<AActor>> ShootTargets;
	double NextTargetTime = 0.0;
	bool bShouldRecordPositions = false;
	int32 NumBots = 50;
	int32 NumPlayers = 1;
	float WarmupSeconds = 10.0f;
	float RecordSeconds = 20.0f;
	
	TArray<float> FrameTimes;
	TArray<float> BusyTimes;
	double FirstPawnTime = 0.0;
	double ReadyTime = 0.0;
	double RecordStartTime = 0.0;
	double LastFrameTime = 0.0;
	double FinishTime = 0.0;
	int32 StartSimulationFrame = 0;
	FGunsmithNetworkTotals StartNetworkTotals;
	TMap<TWeakObjectPtr<AGunsmithMoverCharacter>, FVector> StartLocations;
	TSet<TWeakObjectPtr<AGunsmithMoverCharacter>> MovingCharacters;
	bool bHasSpawnedBots = false;
};
