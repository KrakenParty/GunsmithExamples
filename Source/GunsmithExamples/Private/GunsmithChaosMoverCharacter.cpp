// Copyright Kraken Party Limited. All Rights Reserved.

#include "GunsmithChaosMoverCharacter.h"

#include "Game/GunsmithChaosMoverComponent.h"

AGunsmithChaosMoverCharacter::AGunsmithChaosMoverCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass(GunsmithMoverCharacterNames::CharacterMotionComponent, UGunsmithChaosMoverComponent::StaticClass()))
{
	SetReplicatingMovement(true);
	SetPhysicsReplicationMode(EPhysicsReplicationMode::Resimulation);
	
	// The capsule is rounded to its replicated precision every physics step, and byte components would turn it in 1.4 degree steps
	GetReplicatedMovement_Mutable().RotationQuantizationLevel = ERotatorQuantization::ShortComponents;
}
