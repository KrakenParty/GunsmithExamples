// Copyright Kraken Party Limited. All Rights Reserved.

#include "Game/Tests/GunsmithPerformanceTestSubsystem.h"

#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GunsmithMoverCharacter.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Netcode/Backends/GSChaosSubsystem.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "World/GSWorldStateSubsystem.h"

bool UGunsmithPerformanceTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if !UE_BUILD_SHIPPING
	FString Name;
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld() && FParse::Value(FCommandLine::Get(), TEXT("GunsmithPerfTest="), Name);
#else
	return false;
#endif
}

void UGunsmithPerformanceTestSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	
	const TCHAR* CommandLine = FCommandLine::Get();
	FParse::Value(CommandLine, TEXT("GunsmithPerfTest="), TestName);
	FParse::Value(CommandLine, TEXT("PerfBots="), NumBots);
	FParse::Value(CommandLine, TEXT("PerfPlayers="), NumPlayers);
	FParse::Value(CommandLine, TEXT("PerfWarmup="), WarmupSeconds);
	FParse::Value(CommandLine, TEXT("PerfSeconds="), RecordSeconds);
	FParse::Value(CommandLine, TEXT("PerfShootAt="), ShootTargetClassPrefix);
	bShouldRecordPositions = FParse::Param(CommandLine, TEXT("PerfPositions"));
}

void UGunsmithPerformanceTestSubsystem::OnWorldComponentsUpdated(UWorld& World)
{
	Super::OnWorldComponentsUpdated(World);
	
	// Has to be set before BeginPlay. Allows the cost of the replication modes to be compared without changing the level
	if (FParse::Param(FCommandLine::Get(), TEXT("PerfResimulate")))
	{
		FindShootTargets();
		for (const TWeakObjectPtr<AActor>& Target : ShootTargets)
		{
			Target->SetPhysicsReplicationMode(EPhysicsReplicationMode::Resimulation);
		}
	}
}

TStatId UGunsmithPerformanceTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGunsmithPerformanceTestSubsystem, STATGROUP_Tickables);
}

void UGunsmithPerformanceTestSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	const double Now = FPlatformTime::Seconds();
	const bool bIsClient = World->GetNetMode() == NM_Client;
	
	if (FinishTime > 0.0)
	{
#if CSV_PROFILER
		if (FCsvProfiler::Get()->IsCapturing() || FCsvProfiler::Get()->IsWritingFile())
		{
			return;
		}
#endif
		
		// Clients would be disconnected before they finish if the server left first
		if (bIsClient || CountPlayersWithPawns() == 0 || World->GetNetMode() != NM_DedicatedServer || Now - FinishTime > TimeoutSeconds)
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	
	if (ReadyTime <= 0.0)
	{
		if (CountPlayersWithPawns() < (bIsClient ? 1 : NumPlayers))
		{
			return;
		}
		
		if (!bHasSpawnedBots)
		{
			bHasSpawnedBots = true;
			FirstPawnTime = Now;
			
			if (!bIsClient)
			{
				SpawnBots(World, NumBots);
			}
			
			const APlayerController* PlayerController = World->GetFirstPlayerController();
			AGunsmithMoverCharacter* Player = PlayerController && PlayerController->IsLocalController() ? Cast<AGunsmithMoverCharacter>(PlayerController->GetPawn()) : nullptr;
			if (Player && !FParse::Param(FCommandLine::Get(), TEXT("PerfStandStill")))
			{
				Player->EnableDebugMovement(1);
			}
		}
		
		if (CountCharacters() >= NumPlayers + NumBots || Now - FirstPawnTime > TimeoutSeconds)
		{
			ReadyTime = Now;
		}
		return;
	}
	
	if (Now - ReadyTime < WarmupSeconds)
	{
		return;
	}
	
	ShootAtTargets();
	RecordFrame();
	
	if (Now - RecordStartTime >= RecordSeconds)
	{
		SaveReport();
		FinishTime = Now;
#if CSV_PROFILER
		if (FCsvProfiler::Get()->IsCapturing())
		{
			FCsvProfiler::Get()->EndCapture();
		}
#endif
	}
#endif
}

int32 UGunsmithPerformanceTestSubsystem::SpawnBots(UWorld* World, int32 NumToSpawn)
{
	int32 NumSpawned = 0;
	
#if !UE_BUILD_SHIPPING
	const APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
	const AGunsmithMoverCharacter* Player = PlayerController ? Cast<AGunsmithMoverCharacter>(PlayerController->GetPawn()) : nullptr;
	if (!Player)
	{
		return 0;
	}
	
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	
	for (int32 Index = 0; Index < NumToSpawn; Index++)
	{
		const float Row = static_cast<float>(Index / NumBotsPerRow) + 1.5f;
		const float Column = static_cast<float>(Index % NumBotsPerRow) - (NumBotsPerRow - 1) * 0.5f;
		const FVector Location = Player->GetActorLocation() + FVector(Row, Column, 0.0f) * BotSpacing;
		if (AGunsmithMoverCharacter* Bot = World->SpawnActor<AGunsmithMoverCharacter>(Player->GetClass(), Location, FRotator::ZeroRotator, SpawnParams))
		{
			Bot->SpawnDefaultController();
			Bot->EnableDebugMovement(1);
			NumSpawned++;
		}
	}
#endif
	
	return NumSpawned;
}

void UGunsmithPerformanceTestSubsystem::RecordFrame()
{
	const double Now = FPlatformTime::Seconds();
	if (RecordStartTime <= 0.0)
	{
		RecordStartTime = Now;
		LastFrameTime = Now;
		StartSimulationFrame = GetSimulationFrame();
		StartNetworkTotals = GetNetworkTotals();
#if CSV_PROFILER
		if (FParse::Param(FCommandLine::Get(), TEXT("PerfCsv")))
		{
			FCsvProfiler::Get()->BeginCapture();
		}
#endif
		return;
	}
	
	const double FrameTime = Now - LastFrameTime;
	LastFrameTime = Now;
	FrameTimes.Add(static_cast<float>(FrameTime * 1000.0));
	// Leaves out the time spent waiting for the frame rate limit
	BusyTimes.Add(static_cast<float>(FMath::Max(FrameTime - FApp::GetIdleTime(), 0.0) * 1000.0));
	FindMovingCharacters();
	RecordPositions();
}

void UGunsmithPerformanceTestSubsystem::ShootAtTargets()
{
#if !UE_BUILD_SHIPPING
	const APlayerController* PlayerController = ShootTargetClassPrefix.IsEmpty() ? nullptr : GetWorld()->GetFirstPlayerController();
	AGunsmithMoverCharacter* Player = PlayerController && PlayerController->IsLocalController() ? Cast<AGunsmithMoverCharacter>(PlayerController->GetPawn()) : nullptr;
	if (!Player)
	{
		return;
	}
	
	if (ShootTargets.IsEmpty())
	{
		FindShootTargets();
	}
	
	constexpr double SecondsPerTarget = 0.5;
	const double Now = FPlatformTime::Seconds();
	if (Now >= NextTargetTime && !ShootTargets.IsEmpty())
	{
		NextTargetTime = Now + SecondsPerTarget;
		if (const AActor* Target = ShootTargets[FMath::RandHelper(ShootTargets.Num())].Get())
		{
			Player->DebugLookAt(Target->GetActorLocation());
		}
	}
	
	static const TCHAR* ShootActionPath = TEXT("/Game/Inputs/IA_Shoot.IA_Shoot");
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer());
	if (const UInputAction* ShootAction = LoadObject<UInputAction>(nullptr, ShootActionPath); ShootAction && InputSubsystem)
	{
		InputSubsystem->InjectInputForAction(ShootAction, FInputActionValue(true), {}, {});
	}
#endif
}

void UGunsmithPerformanceTestSubsystem::FindShootTargets()
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!ShootTargetClassPrefix.IsEmpty() && It->GetClass()->GetName().StartsWith(ShootTargetClassPrefix))
		{
			ShootTargets.Add(*It);
		}
	}
}

void UGunsmithPerformanceTestSubsystem::RecordPositions()
{
	const UGSChaosSubsystem* ChaosSubsystem = bShouldRecordPositions ? GetWorld()->GetSubsystem<UGSChaosSubsystem>() : nullptr;
	if (!ChaosSubsystem)
	{
		return;
	}
	
	const double PresentationFrame = ChaosSubsystem->GetPresentationFrame();
	for (TActorIterator<AGunsmithMoverCharacter> It(GetWorld()); It; ++It)
	{
		double Frame = PresentationFrame;
		if (ChaosSubsystem->ShouldInterpolateActor(*It))
		{
			ChaosSubsystem->GetInterpolatedFrame(Frame);
		}
		
		const FVector Location = It->GetActorLocation();
		Positions += FString::Printf(TEXT("%.4f,%.3f,%.3f,%d,%s,%d,%.2f,%.2f,%.2f\n"), LastFrameTime - RecordStartTime, Frame, PresentationFrame, ChaosSubsystem->GetLatestReceivedFrame(),
			*It->GetName(), static_cast<int32>(It->GetLocalRole()), Location.X, Location.Y, Location.Z);
	}
}

void UGunsmithPerformanceTestSubsystem::SaveReport() const
{
	auto Summarize = [](TArray<float> Times)
	{
		if (Times.IsEmpty())
		{
			return FString(TEXT("{}"));
		}
		
		Times.Sort();
		double Total = 0.0;
		for (const float Time : Times)
		{
			Total += Time;
		}
		return FString::Printf(TEXT("{ \"average\": %.2f, \"median\": %.2f, \"p95\": %.2f, \"max\": %.2f }"), Total / Times.Num(), Times[Times.Num() / 2], Times[(Times.Num() - 1) * 95 / 100], Times.Last());
	};
	
	const double Seconds = LastFrameTime - RecordStartTime;
	const ENetMode NetMode = GetWorld()->GetNetMode();
	const TCHAR* Role = NetMode == NM_Client ? TEXT("Client") : NetMode == NM_DedicatedServer ? TEXT("Server") : NetMode == NM_ListenServer ? TEXT("Host") : TEXT("Standalone");
	const int32 NumSimulationFrames = GetSimulationFrame() - StartSimulationFrame;
	
	const FGunsmithNetworkTotals Totals = GetNetworkTotals();
	const double SecondsPerConnection = Seconds * FMath::Max(Totals.Connections, 1);
	const FString Network = FString::Printf(TEXT("{ \"connections\": %d, \"sentKBps\": %.2f, \"receivedKBps\": %.2f, \"packetsPerSecond\": %.1f, \"packetsLost\": %lld, \"limitKBps\": %.0f }"),
		Totals.Connections, (Totals.BytesSent - StartNetworkTotals.BytesSent) / SecondsPerConnection / 1000.0, (Totals.BytesReceived - StartNetworkTotals.BytesReceived) / SecondsPerConnection / 1000.0,
		(Totals.PacketsSent - StartNetworkTotals.PacketsSent) / SecondsPerConnection, Totals.PacketsLost - StartNetworkTotals.PacketsLost, Totals.BytesPerSecondLimit / 1000.0);
	
	const FString Report = FString::Printf(TEXT("{\n\t\"name\": \"%s\",\n\t\"role\": \"%s\",\n\t\"seconds\": %.2f,\n\t\"framesPerSecond\": %.2f,\n\t\"simulationFramesPerSecond\": %.2f,\n\t\"characters\": %d,\n\t\"movingCharacters\": %d,\n\t\"frameMs\": %s,\n\t\"busyMs\": %s,\n\t\"network\": %s\n}\n"),
		*TestName, Role, Seconds, FrameTimes.Num() / Seconds, NumSimulationFrames / Seconds, CountCharacters(), MovingCharacters.Num(), *Summarize(FrameTimes), *Summarize(BusyTimes), *Network);
	
	const FString FileName = FPaths::ProjectSavedDir() / TEXT("Gunsmith/Performance") / FString::Printf(TEXT("%s_%s_%u"), *TestName, Role, FPlatformProcess::GetCurrentProcessId());
	FFileHelper::SaveStringToFile(Report, *(FileName + TEXT(".json")));
	if (!Positions.IsEmpty())
	{
		FFileHelper::SaveStringToFile(TEXT("Time,Frame,PresentationFrame,LatestReceivedFrame,Character,Role,X,Y,Z\n") + Positions, *(FileName + TEXT("_Positions.csv")));
	}
}

void UGunsmithPerformanceTestSubsystem::FindMovingCharacters()
{
	for (TActorIterator<AGunsmithMoverCharacter> It(GetWorld()); It; ++It)
	{
		const FVector Location = It->GetActorLocation();
		if (FVector::DistSquared(StartLocations.FindOrAdd(*It, Location), Location) > FMath::Square(10.0))
		{
			MovingCharacters.Add(*It);
		}
	}
}

int32 UGunsmithPerformanceTestSubsystem::CountCharacters() const
{
	int32 Count = 0;
	for (TActorIterator<AGunsmithMoverCharacter> It(GetWorld()); It; ++It)
	{
		Count++;
	}
	return Count;
}

int32 UGunsmithPerformanceTestSubsystem::CountPlayersWithPawns() const
{
	int32 Count = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		Count += It->IsValid() && (*It)->GetPawn() ? 1 : 0;
	}
	return Count;
}

int32 UGunsmithPerformanceTestSubsystem::GetSimulationFrame() const
{
	const UGSWorldStateSubsystem* WorldState = GetWorld()->GetSubsystem<UGSWorldStateSubsystem>();
	return WorldState ? WorldState->GetCurrentSimulationFrameIndex().ServerFrame : 0;
}

FGunsmithNetworkTotals UGunsmithPerformanceTestSubsystem::GetNetworkTotals() const
{
	FGunsmithNetworkTotals Totals;
	const UNetDriver* NetDriver = GetWorld()->GetNetDriver();
	if (!NetDriver)
	{
		return Totals;
	}
	
	TArray<UNetConnection*> Connections;
	Connections.Append(NetDriver->ClientConnections);
	Connections.Add(NetDriver->ServerConnection);
	for (const UNetConnection* Connection : Connections)
	{
		if (Connection)
		{
			Totals.Connections++;
			Totals.BytesSent += Connection->OutTotalBytes;
			Totals.BytesReceived += Connection->InTotalBytes;
			Totals.PacketsSent += Connection->OutTotalPackets;
			Totals.PacketsLost += Connection->OutTotalPacketsLost;
			Totals.BytesPerSecondLimit = Connection->CurrentNetSpeed;
		}
	}
	return Totals;
}
