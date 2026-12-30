// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/GunsmithGameMode.h"
#include "GunsmithCastleGameMode.generated.h"

DECLARE_MULTICAST_DELEGATE(FGunsmithTakeRestartedDelegate);

/**
 *	A sandbox where every replicated physics object placed in the level can be put back to start another take
 */
UCLASS()
class GUNSMITHEXAMPLES_API AGunsmithCastleGameMode : public AGunsmithGameMode
{
	GENERATED_BODY()

public:
	AGunsmithCastleGameMode();
	
	// AGameModeBase Begin
	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	// AGameModeBase End
	
	// Puts every physics object back and respawns the players, without anyone having to reconnect
	UFUNCTION(BlueprintCallable, Category = "Mode")
	void RestartTake();
	
	bool IsRestarting() const { return RestartTimerHandle.IsValid(); }
	
	// Called once everything is back in place
	FGunsmithTakeRestartedDelegate OnTakeRestarted;

protected:
	// The longest time in seconds to wait for projectiles to finish before restarting
	UPROPERTY(EditDefaultsOnly, Category = "Mode")
	float MaxProjectileWaitTime = 4.0f;

private:
	TMap<TWeakObjectPtr<AActor>, FTransform> StartTransforms;
	FTimerHandle RestartTimerHandle;
	double RestartStartTime = 0.0;
	
	void SaveStartTransforms();
	void TryFinishRestart();
	void ResetPhysicsObjects();
};
