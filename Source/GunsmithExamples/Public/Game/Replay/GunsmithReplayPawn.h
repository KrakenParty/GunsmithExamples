// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GunsmithReplayPawn.generated.h"

class UCameraComponent;

/**
 *	The camera for replays. Moved by the replay player controller
 */
UCLASS()
class GUNSMITHEXAMPLES_API AGunsmithReplayPawn : public APawn
{
	GENERATED_BODY()

public:
	AGunsmithReplayPawn();
	
	void SetView(const FVector& Location, const FRotator& Rotation, float FieldOfView);
	UCameraComponent* GetCamera() const { return Camera; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;
};
