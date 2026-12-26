// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "Misc/EngineVersionComparison.h"

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)

#include "CoreMinimal.h"
#include "GunsmithTestTypes.h"

class UNetConnection;
class UWorld;

struct FGunsmithNetworkCounters
{
	uint32 ConnectionId = 0;
	int64 Bytes = 0;
	int64 Packets = 0;
	int64 PacketsLost = 0;
	int32 BytesPerSecondLimit = 0;
};

// Records how much the server sends to each client while the script runs
class FGunsmithNetworkRecorder
{
public:
	void Reset();
	void RecordFrame(const UWorld* ServerWorld);
	
	FGunsmithNetworkReport Summarize() const;
	
private:
	static FGunsmithNetworkCounters ReadCounters(const UNetConnection& Connection);
	
	TArray<FGunsmithNetworkCounters> FirstCounters;
	TArray<FGunsmithNetworkCounters> LastCounters;
	double StartRealTime = 0.0;
	double LastRealTime = 0.0;
	double StartGameTime = 0.0;
	double LastGameTime = 0.0;
	int32 StartSimulationFrame = INDEX_NONE;
	int32 LastSimulationFrame = INDEX_NONE;
	int32 NumFrames = 0;
	int32 NumCharacters = 0;
	int32 NumMovingCharacters = 0;
	bool bIsUsingIris = false;
};

#endif
