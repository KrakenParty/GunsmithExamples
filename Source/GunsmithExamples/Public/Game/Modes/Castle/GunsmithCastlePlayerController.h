// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/GunsmithPlayerController.h"
#include "GunsmithCastlePlayerController.generated.h"

/**
 *	Lets any player restart the take, and records a replay of every take
 */
UCLASS()
class GUNSMITHEXAMPLES_API AGunsmithCastlePlayerController : public AGunsmithPlayerController
{
	GENERATED_BODY()

public:
	// APlayerController Begin
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
	// APlayerController End
	
	UFUNCTION(Server, Reliable, Category = "Gunsmith")
	void Server_RestartTake();
	
	// Records a replay of the new take, and saves the last one
	UFUNCTION(Client, Reliable, Category = "Gunsmith")
	void Client_StartTake();

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	FKey RestartTakeKey = EKeys::K;
	
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	FKey ReplayMarkerKey = EKeys::M;
	
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	FKey ReplayListKey = EKeys::L;
	
	UPROPERTY(EditDefaultsOnly, Category = "Replay")
	bool bRecordTakes = true;
	
	void OnRestartTakePressed();
	void OnReplayMarkerPressed();
	void OnReplayListPressed();
};
