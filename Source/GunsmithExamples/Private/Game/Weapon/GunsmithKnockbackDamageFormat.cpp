// Copyright Kraken Party Limited. All Rights Reserved.


#include "Game/Weapon/GunsmithKnockbackDamageFormat.h"

#include "DrawDebugHelpers.h"
#include "GSGameplayLibrary.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GunsmithMoverCharacter.h"
#include "Character/GSMoverComponent.h"
#include "Debug/GSDeterminismLog.h"
#include "DefaultMovementSet/InstantMovementEffects/BasicInstantMovementEffects.h"
#include "Netcode/GSRollbackComponent.h"
#include "World/GSWorldStateSubsystem.h"
#include "Game/GunsmithChaosApplyVelocityEffect.h"
#include "GameFramework/Controller.h"
#include "GSChaosGameplayLibrary.h"
#include "Runtime/Launch/Resources/Version.h"

UGunsmithKnockbackDamageFormat::UGunsmithKnockbackDamageFormat()
{
	// Lets players launch themselves
	bCanHitSelf = true;
}

void UGunsmithKnockbackDamageFormat::DamageTarget(const FHitResult& InitialHit, const FVector& DamageLocation, AActor* HitActor,
                                                  const FGSRadialDamageDealt& DamageInfo, int32 Frame, AActor* Instigator, AController* InstigatingController,
                                                  const FGSDamageFormatDebugSetup& DebugSetup, float CustomMultiplier, bool bShouldReapplyOnReconcile,
                                                  EGSDamageApplicationMode DamageApplicationMode)
{
	Super::DamageTarget(InitialHit, DamageLocation, HitActor, DamageInfo, Frame, Instigator, InstigatingController, DebugSetup,
	                    CustomMultiplier, bShouldReapplyOnReconcile, DamageApplicationMode);

	const bool bUsesChaos = GetUsesChaos();
	AGunsmithMoverCharacter* MoverCharacter = Cast<AGunsmithMoverCharacter>(HitActor);
	UGSMoverComponent* MoverComponent = MoverCharacter ? MoverCharacter->GetMoverComponent() : nullptr;

	// Characters are launched through their movement component, anything else needs to be simulating to receive a force
	UPrimitiveComponent* PhysicsComponent = nullptr;
	if (!MoverCharacter && bUsesChaos && IsValid(HitActor))
	{
		PhysicsComponent = FindSimulatingComponent(HitActor, DamageInfo.HitResult.GetComponent());
	}

	if (!MoverComponent && !PhysicsComponent)
	{
		return;
	}

	const float HitRadius = OuterDamageRadius.GetModifiedValue();
	const float HitStrength = FVector::Dist(DamageInfo.HitResult.Location, DamageLocation) / FMath::Max(HitRadius, 0.01f);
	const float LaunchStrength = LaunchPower.GetValue(1.0f - HitStrength);

	// The closest point can be in any direction after a direct hit, so the center is used
	const UPrimitiveComponent* LaunchedComponent = MoverCharacter ? Cast<UPrimitiveComponent>(MoverCharacter->GetRootComponent()) : PhysicsComponent;
	FVector TargetCenter = LaunchedComponent ? GetVictimCenter(LaunchedComponent, UGSGameplayLibrary::ShouldUsePhysicsThreadData(bUsesChaos)) : FVector(DamageInfo.HitResult.Location);
	
	// Matches the direction that the shooter's client predicts
	const bool bCanBeRewound = MoverCharacter && HitActor != Instigator && (HitActor->HasAuthority() || MoverCharacter->IsLocallyControlled());
	const UGSRollbackComponent* RollbackComponent = bCanBeRewound ? UGSGameplayLibrary::GetRollbackComponentFromActor(HitActor) : nullptr;
	if (RollbackComponent)
	{
		RollbackComponent->GetRolledBackOwnerLocation(TargetCenter);
	}
	
	FVector HitVector = TargetCenter - DamageLocation;
	const FVector HitVectorNormalized = HitVector.GetSafeNormal();

	// Physics objects can be at any rotation so their up vector can't be used to find the ground
	const FVector TargetUpVector = MoverCharacter ? MoverCharacter->GetActorUpVector() : FVector::UpVector;
	const FQuat RotationBetween = FQuat::FindBetween(TargetUpVector, HitVectorNormalized);
	const float AngleBetween = RotationBetween.GetAngle();

	// Ensure the hit is away from the ground
	const float DesiredDegrees = 90.0f - MinLaunchAngle;
	const float DesiredLaunchAngle = FMath::DegreesToRadians(DesiredDegrees);
	if (MinLaunchAngle != 0.0f && AngleBetween > DesiredLaunchAngle)
	{
		HitVector = FMath::VInterpNormalRotationTo(TargetUpVector, HitVectorNormalized, 1.0f, DesiredDegrees);
	}
	
	if (PhysicsComponent)
	{
		// Applied on the damage frame so the authority pushes the body on the same frame as the client that predicted the hit
		const FVector Impulse = GetBurstDirection(HitVector.GetSafeNormal(), InitialHit.ImpactNormal) * LaunchStrength;
		if (PhysicsComponent == DamageInfo.HitResult.GetComponent())
		{
			UGSChaosGameplayLibrary::AddImpulseToHit_PhysicsThread(DamageInfo.HitResult, Impulse, true, Frame);
		}
		else
		{
			UGSChaosGameplayLibrary::AddImpulse_PhysicsThread(PhysicsComponent, Impulse, NAME_None, true, Frame);
		}

		return;
	}

	GS_LOG_DETERMINISM(1, HitActor, "CharLaunch", Frame, "Target=%s Velocity=%s From=%s", *GetNameSafe(HitActor), *FGSDeterminismLog::ToString(HitVector.GetSafeNormal() * LaunchStrength), *FGSDeterminismLog::ToString(DamageLocation));
	
	if (bUsesChaos)
	{
		const TSharedRef<FGunsmithChaosApplyVelocityEffect> LaunchEffect = MakeShared<FGunsmithChaosApplyVelocityEffect>();
		LaunchEffect->VelocityToApply = HitVector.GetSafeNormal() * LaunchStrength;
		LaunchEffect->bAdditiveVelocity = true;
		LaunchEffect->ForceMovementMode = DefaultModeNames::Falling;
		
		// Clients only resimulate their own projectiles
		const bool bRequeuedByResim = InstigatingController && InstigatingController->IsLocalController();
		if (UGSChaosGameplayLibrary::QueueInstantMovementEffect_PhysicsThread(MoverComponent, LaunchEffect, Frame, bRequeuedByResim))
		{
			return;
		}
	}
	
	AsyncTask(ENamedThreads::GameThread, [bUsesChaos, HitVector, LaunchStrength, Frame, WeakMoverComponent = TWeakObjectPtr<UGSMoverComponent>(MoverComponent)]()
	{
		if (UGSMoverComponent* StrongMoverComponent = WeakMoverComponent.Get())
		{
			if (const UGSWorldStateSubsystem* WorldStateSubsystem = UWorld::GetSubsystem<UGSWorldStateSubsystem>(StrongMoverComponent->GetWorld()))
			{
				GS_LOG_DETERMINISM(1, StrongMoverComponent, "CharLaunchQueue", WorldStateSubsystem->GetCurrentSimulationFrameIndex().ServerFrame, "Target=%s Requested=%d", *GetNameSafe(StrongMoverComponent->GetOwner()), Frame);
			}
			
			// Create a new impulse to be added to the Mover component
			TSharedPtr<FApplyVelocityEffect> LaunchEffect;
			if (bUsesChaos)
			{
				LaunchEffect = MakeShared<FGunsmithChaosApplyVelocityEffect>();
			}
			else
			{
				LaunchEffect = MakeShared<FApplyVelocityEffect>();
			}
			
			LaunchEffect->VelocityToApply = HitVector.GetSafeNormal() * LaunchStrength;
			LaunchEffect->bAdditiveVelocity = true;
			LaunchEffect->ForceMovementMode = DefaultModeNames::Falling;

#if ENGINE_MAJOR_VERSION >= 5 && ENGINE_MINOR_VERSION >= 9
			StrongMoverComponent->QueueInstantMovementEffect(FQueueInstantMovementEffectParams(LaunchEffect));
#else
			StrongMoverComponent->QueueInstantMovementEffect(LaunchEffect);
#endif
		}
	});
}

FVector UGunsmithKnockbackDamageFormat::GetBurstDirection(const FVector& Direction, const FVector& SurfaceNormal) const
{
	if (SurfaceBurst <= 0.0f || SurfaceNormal.IsNearlyZero())
	{
		return Direction;
	}
	
	const FVector AlongSurface = FVector::VectorPlaneProject(Direction, SurfaceNormal);
	const float AwayFromSurface = FMath::Abs(Direction | SurfaceNormal) + SurfaceBurst;
	return (AlongSurface + SurfaceNormal * AwayFromSurface).GetSafeNormal();
}

bool UGunsmithKnockbackDamageFormat::CanDamageTarget_Implementation(AActor* Target, AActor* DamageCauser)
{
	// Force only targets can be hit, but have no health to damage
	return !IsForceOnlyTarget(Target) && Super::CanDamageTarget_Implementation(Target, DamageCauser);
}

bool UGunsmithKnockbackDamageFormat::ComponentIsDamageableFrom_Implementation(UPrimitiveComponent* VictimComp, const FVector& Origin, const TArray<AActor*>& IgnoredActors, ECollisionChannel TraceChannel, FHitResult& OutHitResult)
{
	if (!bPushesObjectsBehindCover || !IsForceOnlyTarget(VictimComp->GetOwner()))
	{
		return Super::ComponentIsDamageableFrom_Implementation(VictimComp, Origin, IgnoredActors, TraceChannel, OutHitResult);
	}
	
	const FVector Center = GetVictimCenter(VictimComp, UGSGameplayLibrary::ShouldUsePhysicsThreadData(true));
	OutHitResult = FHitResult(VictimComp->GetOwner(), VictimComp, Center, (Origin - Center).GetSafeNormal());
	return true;
}

bool UGunsmithKnockbackDamageFormat::CanHitTarget_Implementation(AActor* Target, AActor* DamageCauser)
{
	if (!IsForceOnlyTarget(Target))
	{
		return Super::CanHitTarget_Implementation(Target, DamageCauser);
	}

	if (!bCanHitSelf && DamageCauser == Target)
	{
		return false;
	}

	return PassesTargetCheck(Target, DamageCauser);
}

bool UGunsmithKnockbackDamageFormat::GetUsesChaos() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const UGSWorldStateSubsystem* WorldStateSubsystem = World->GetSubsystem<UGSWorldStateSubsystem>())
		{
			return WorldStateSubsystem->GetUsesAsyncPhysics();
		}
	}

	return false;
}

bool UGunsmithKnockbackDamageFormat::IsForceOnlyTarget(const AActor* Target) const
{
	// Only apply forces to non-movers in chaos
	if (!GetUsesChaos())
	{
		return false;
	}
	
	if (!IsValid(Target) || Target->IsA<AGunsmithMoverCharacter>() || UGSGameplayLibrary::GetHealthComponentFromActor(Target))
	{
		return false;
	}

	return FindSimulatingComponent(Target) != nullptr;
}

UPrimitiveComponent* UGunsmithKnockbackDamageFormat::FindSimulatingComponent(const AActor* Actor,
	UPrimitiveComponent* PreferredComponent)
{
	if (IsValid(PreferredComponent) && PreferredComponent->GetOwner() == Actor && PreferredComponent->IsSimulatingPhysics())
	{
		return PreferredComponent;
	}

	TInlineComponentArray<UPrimitiveComponent*> PrimitiveComponents(Actor);
	for (UPrimitiveComponent* PrimitiveComponent : PrimitiveComponents)
	{
		if (PrimitiveComponent->IsSimulatingPhysics())
		{
			return PrimitiveComponent;
		}
	}

	return nullptr;
}
