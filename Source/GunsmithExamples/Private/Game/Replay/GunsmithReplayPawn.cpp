// Copyright Kraken Party Limited. All Rights Reserved.

#include "Game/Replay/GunsmithReplayPawn.h"

#include "Camera/CameraComponent.h"

AGunsmithReplayPawn::AGunsmithReplayPawn()
{
	PrimaryActorTick.bCanEverTick = false;
	
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->bConstrainAspectRatio = false;
	RootComponent = Camera;
}

void AGunsmithReplayPawn::SetView(const FVector& Location, const FRotator& Rotation, float FieldOfView)
{
	SetActorLocationAndRotation(Location, Rotation);
	Camera->SetFieldOfView(FieldOfView);
}
