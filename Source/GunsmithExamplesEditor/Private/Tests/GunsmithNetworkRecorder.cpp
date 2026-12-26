// Copyright Kraken Party Limited. All Rights Reserved.

#include "GunsmithNetworkRecorder.h"

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)

#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GunsmithMoverCharacter.h"
#include "World/GSWorldStateSubsystem.h"

void FGunsmithNetworkRecorder::Reset()
{
	*this = FGunsmithNetworkRecorder();
}

void FGunsmithNetworkRecorder::RecordFrame(const UWorld* ServerWorld)
{
	const UNetDriver* NetDriver = ServerWorld ? ServerWorld->GetNetDriver() : nullptr;
	const UGSWorldStateSubsystem* WorldState = ServerWorld ? ServerWorld->GetSubsystem<UGSWorldStateSubsystem>() : nullptr;
	if (!NetDriver || !WorldState)
	{
		return;
	}
	
	LastCounters.Reset();
	for (const UNetConnection* Connection : NetDriver->ClientConnections)
	{
		if (Connection)
		{
			LastCounters.Add(ReadCounters(*Connection));
		}
	}
	
	LastRealTime = FPlatformTime::Seconds();
	LastGameTime = ServerWorld->GetTimeSeconds();
	LastSimulationFrame = WorldState->GetCurrentSimulationFrameIndex().ServerFrame;
	if (StartSimulationFrame == INDEX_NONE)
	{
		FirstCounters = LastCounters;
		StartRealTime = LastRealTime;
		StartGameTime = LastGameTime;
		StartSimulationFrame = LastSimulationFrame;
		bIsUsingIris = NetDriver->IsUsingIrisReplication();
		return;
	}
	
	NumFrames++;
	NumCharacters = 0;
	int32 NumMoving = 0;
	for (TActorIterator<AGunsmithMoverCharacter> It(ServerWorld); It; ++It)
	{
		NumCharacters++;
		NumMoving += It->GetVelocity().IsNearlyZero(1.0) ? 0 : 1;
	}
	NumMovingCharacters = FMath::Max(NumMovingCharacters, NumMoving);
}

FGunsmithNetworkReport FGunsmithNetworkRecorder::Summarize() const
{
	FGunsmithNetworkReport Report;
	const double Seconds = LastGameTime - StartGameTime;
	if (NumFrames == 0 || Seconds <= 0.0)
	{
		return Report;
	}
	
	Report.Seconds = static_cast<float>(Seconds);
	Report.FramesPerSecond = static_cast<float>(NumFrames / (LastRealTime - StartRealTime));
	Report.SimulationFramesPerFrame = static_cast<float>(LastSimulationFrame - StartSimulationFrame) / NumFrames;
	Report.Characters = NumCharacters;
	Report.MovingCharacters = NumMovingCharacters;
	Report.bIris = bIsUsingIris;
	
	for (const FGunsmithNetworkCounters& Last : LastCounters)
	{
		const FGunsmithNetworkCounters* First = FirstCounters.FindByPredicate([&Last](const FGunsmithNetworkCounters& Counters) { return Counters.ConnectionId == Last.ConnectionId; });
		if (!First)
		{
			continue;
		}
		
		FGunsmithNetworkClientSummary& Client = Report.Clients.AddDefaulted_GetRef();
		Client.KilobytesPerSecond = static_cast<float>((Last.Bytes - First->Bytes) / Seconds / 1000.0);
		Client.PacketsPerSecond = static_cast<float>((Last.Packets - First->Packets) / Seconds);
		Client.PacketsLost = static_cast<int32>(Last.PacketsLost - First->PacketsLost);
		Client.LimitKilobytesPerSecond = Last.BytesPerSecondLimit / 1000.0f;
	}
	
	return Report;
}

FGunsmithNetworkCounters FGunsmithNetworkRecorder::ReadCounters(const UNetConnection& Connection)
{
	FGunsmithNetworkCounters Counters;
	Counters.ConnectionId = Connection.GetUniqueID();
	Counters.Bytes = Connection.OutTotalBytes;
	Counters.Packets = Connection.OutTotalPackets;
	Counters.PacketsLost = Connection.OutTotalPacketsLost;
	Counters.BytesPerSecondLimit = Connection.CurrentNetSpeed;
	return Counters;
}

#endif
