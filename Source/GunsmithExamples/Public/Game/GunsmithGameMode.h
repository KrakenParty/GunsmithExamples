// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "GunsmithGameMode.generated.h"

class FOnlineSessionSettings;

/**
 *	A basic game mode that respawns characters after death
 */
UCLASS()
class GUNSMITHEXAMPLES_API AGunsmithGameMode : public AGameMode
{
	GENERATED_BODY()
	
public:
	static FName SessionName;
	static FName SearchParam;
	static int32 BuildUniqueId;
	
	// AGameModeBase Begin
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual bool IsHandlingReplays() override;
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;
	// AGameModeBase End

	// Called when the session for this game is ready
	virtual void OnSessionCreated() {}
	
	static void DestroyOnlineSession();

protected:
	TArray<FTimerHandle> PendingRespawnHandles;

	// If true, characters will be respawned after death
	UPROPERTY(EditDefaultsOnly, Category = "Mode")
	bool bShouldAutoRespawn = true;
	
	// How long to wait before spawning a character after death
	UPROPERTY(EditDefaultsOnly, Category = "Mode", meta=(EditCondition="bShouldAutoRespawn==true"))
	float RespawnTime = 5.0f;

	// Create a session when hosting, so that other players can join with its code
	UPROPERTY(EditDefaultsOnly, Category = "Mode")
	bool bCreateOnlineSession = false;

	void StartRespawn(AController* Controller, float Time);
	
	static FOnlineSessionSettings CreateSessionSettings(bool bAllowInvites);
	
private:
	bool bHasRequestedSession = false;
	
	// Called when a pawn dies to start the respawn timer
	UFUNCTION()
	virtual void OnPawnDeath(UGSHealthComponent* HealthComponent, const FGSDamageRecord& DamageRecord, bool bIsPredicted);

	void RespawnPlayer(AController* Controller, FTimerHandle Handle);
};
