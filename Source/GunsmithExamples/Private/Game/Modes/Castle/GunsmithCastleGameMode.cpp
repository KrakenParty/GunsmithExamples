// Copyright Kraken Party Limited. All Rights Reserved.

#include "Game/Modes/Castle/GunsmithCastleGameMode.h"

#include "EngineUtils.h"
#include "TimerManager.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Game/Modes/Castle/GunsmithCastlePlayerController.h"
#include "World/GSWorldStateSubsystem.h"

static FAutoConsoleCommandWithWorld FCmdGunsmithRestartTake
(
	TEXT("Gunsmith.RestartTake"),
	TEXT("Puts every physics object back and respawns the players. Only works on the server"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](const UWorld* InWorld)
	{
		if (AGunsmithCastleGameMode* GameMode = InWorld ? InWorld->GetAuthGameMode<AGunsmithCastleGameMode>() : nullptr)
		{
			GameMode->RestartTake();
		}
	})
);

AGunsmithCastleGameMode::AGunsmithCastleGameMode()
{
	bCreateOnlineSession = true;
}

void AGunsmithCastleGameMode::StartPlay()
{
	SaveStartTransforms();
	
	Super::StartPlay();
}

void AGunsmithCastleGameMode::RestartPlayer(AController* NewPlayer)
{
	// Everyone is spawned once the restart is finished
	if (!IsRestarting())
	{
		Super::RestartPlayer(NewPlayer);
	}
}

void AGunsmithCastleGameMode::RestartTake()
{
	if (IsRestarting())
	{
		return;
	}
	
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		if (APawn* Pawn = Controller ? Controller->GetPawn() : nullptr)
		{
			Pawn->Destroy();
		}
	}
	
	RestartStartTime = GetWorld()->GetTimeSeconds();
	GetWorld()->GetTimerManager().SetTimer(RestartTimerHandle, this, &AGunsmithCastleGameMode::TryFinishRestart, 0.1f, true);
}

void AGunsmithCastleGameMode::SaveStartTransforms()
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(It->GetRootComponent());
		if (Root && Root->BodyInstance.bSimulatePhysics && It->GetIsReplicated())
		{
			StartTransforms.Add(*It, It->GetActorTransform());
		}
	}
}

void AGunsmithCastleGameMode::TryFinishRestart()
{
	// Projectiles that are still in the air would knock over the new castle
	const UGSWorldStateSubsystem* WorldState = GetWorld()->GetSubsystem<UGSWorldStateSubsystem>();
	const bool bHasProjectiles = WorldState && WorldState->GetNumActiveProjectiles() > 0;
	if (bHasProjectiles && GetWorld()->GetTimeSeconds() - RestartStartTime < MaxProjectileWaitTime)
	{
		return;
	}
	
	GetWorld()->GetTimerManager().ClearTimer(RestartTimerHandle);
	ResetPhysicsObjects();
	
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* Controller = It->Get())
		{
			RestartPlayer(Controller);
		}
		
		if (AGunsmithCastlePlayerController* CastleController = Cast<AGunsmithCastlePlayerController>(It->Get()))
		{
			CastleController->Client_StartTake();
		}
	}
	
	OnTakeRestarted.Broadcast();
}

void AGunsmithCastleGameMode::ResetPhysicsObjects()
{
	for (const TPair<TWeakObjectPtr<AActor>, FTransform>& Pair : StartTransforms)
	{
		const AActor* Actor = Pair.Key.Get();
		UPrimitiveComponent* Root = Actor ? Cast<UPrimitiveComponent>(Actor->GetRootComponent()) : nullptr;
		if (Root)
		{
			Root->SetWorldTransform(Pair.Value, false, nullptr, ETeleportType::TeleportPhysics);
			Root->SetPhysicsLinearVelocity(FVector::ZeroVector);
			Root->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
			Root->PutRigidBodyToSleep();
		}
	}
}
