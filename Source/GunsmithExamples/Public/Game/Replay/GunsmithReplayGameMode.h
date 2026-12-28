// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GunsmithReplayGameMode.generated.h"

/**
 *	Used instead of the map's own game mode while watching a replay
 */
UCLASS()
class GUNSMITHEXAMPLES_API AGunsmithReplayGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AGunsmithReplayGameMode();
};
