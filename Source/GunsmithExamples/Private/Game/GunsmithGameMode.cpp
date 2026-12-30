// Copyright Kraken Party Limited. All Rights Reserved.

#include "Game/GunsmithGameMode.h"

#include "GSGameplayLibrary.h"
#include "GSLog.h"
#include "NetworkPredictionWorldManager.h"
#include "Online.h"
#include "OnlineSessionSettings.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Health/GSHealthComponent.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Netcode/GSNetworkLibrary.h"

FName AGunsmithGameMode::SessionName = "GunsmithSession";
FName AGunsmithGameMode::SearchParam = "IDParam";
int32 AGunsmithGameMode::BuildUniqueId = 23745657;

void AGunsmithGameMode::BeginPlay()
{
	Super::BeginPlay();
	
	IOnlineSessionPtr SessionInterface = Online::GetSessionInterface();
	if (!SessionInterface)
	{
		return;
	}
	
	if (GetNetMode() == NM_Standalone)
	{
		// Clients have no game mode to leave the session with, and a session that is still open blocks hosting and joining
		DestroyOnlineSession();
		return;
	}
	
	if (!bCreateOnlineSession)
	{
		return;
	}
	
	FOnlineSessionSettings Settings = CreateSessionSettings(true);
	
	// Generate a hopefully unique room code
	constexpr int32 RoomCodeLength = 5;
	FGuid RoomGuid = FGuid::NewGuid();
	FString RoomCode = RoomGuid.ToString().Mid(0, RoomCodeLength);
	
	Settings.Settings.Emplace(SearchParam, FOnlineSessionSetting(RoomCode, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing));
	Settings.BuildUniqueId = BuildUniqueId;
	
	bHasRequestedSession = SessionInterface->CreateSession(0, SessionName, Settings);
}

void AGunsmithGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	
	if (bHasRequestedSession)
	{
		DestroyOnlineSession();
	}
}

void AGunsmithGameMode::DestroyOnlineSession()
{
	IOnlineSessionPtr SessionInterface = Online::GetSessionInterface();
	if (!SessionInterface)
	{
		return;
	}
	
	// Steam can't leave a lobby that is still being created, and NoSession is the state while an invite is still being joined
	const EOnlineSessionState::Type State = SessionInterface->GetSessionState(SessionName);
	if (State != EOnlineSessionState::NoSession && State != EOnlineSessionState::Creating && State != EOnlineSessionState::Destroying)
	{
		SessionInterface->DestroySession(SessionName);
	}
}

FOnlineSessionSettings AGunsmithGameMode::CreateSessionSettings(bool bAllowInvites)
{
	FOnlineSessionSettings Settings;
	Settings.bUseLobbiesIfAvailable = true;
	Settings.NumPublicConnections = 4;
	
	if (bAllowInvites)
	{
		Settings.bUsesPresence = true;
		Settings.bAllowInvites = true;
		Settings.bAllowJoinViaPresence = true;
		// Steam closes the lobby after the first player joins without this
		Settings.bAllowJoinInProgress = true;
		Settings.bShouldAdvertise = true;
	}
	
	return Settings;
}

bool AGunsmithGameMode::IsHandlingReplays()
{
	// If we're running in PIE, don't record demos
	if (GetWorld() != nullptr && GetWorld()->IsPlayInEditor())
	{
		return false;
	}

	// Overriding base functionality so that we can create replays in Listen Server mode
	return bHandleDedicatedServerReplays && (GetNetMode() == NM_DedicatedServer || GetNetMode() == NM_ListenServer);
}

APawn* AGunsmithGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer,
                                                                     const FTransform& SpawnTransform)
{
	APawn* Pawn =  Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
	
	if (UGSHealthComponent* HealthComponent = UGSGameplayLibrary::GetHealthComponentFromActor(Pawn))
	{
		HealthComponent->OnDeath.AddUniqueDynamic(this, &AGunsmithGameMode::OnPawnDeath);
	}
	
	return Pawn;
}

void AGunsmithGameMode::StartRespawn(AController* Controller, float Time)
{
	if (!Controller)
	{
		return;
	}
	
	Controller->UnPossess();

	// Instantly respawn
	if (Time <= 0.0f)
	{
		RespawnPlayer(Controller, FTimerHandle());
		return;
	}
	
	// Respawn after RespawnTime seconds
	FTimerHandle TimerHandle;
				
	FTimerDelegate TimerDelegate;
	TimerDelegate.BindUObject(this, &AGunsmithGameMode::RespawnPlayer, Controller, TimerHandle);
				
	GetWorld()->GetTimerManager().SetTimer(TimerHandle, TimerDelegate, Time, false);

	PendingRespawnHandles.Emplace(TimerHandle);
}

void AGunsmithGameMode::OnPawnDeath(UGSHealthComponent* HealthComponent, const FGSDamageRecord& DamageRecord, bool bIsPredicted)
{
	if (bShouldAutoRespawn)
	{
		if (APawn* OwningPawn = Cast<APawn>(HealthComponent->GetOwner()))
		{
			if (AController* Controller = OwningPawn->GetController())
			{
				StartRespawn(Controller, RespawnTime);
			}
		}
	}
}

void AGunsmithGameMode::RespawnPlayer(AController* Controller, FTimerHandle Handle)
{
	if (Handle.IsValid())
	{
		PendingRespawnHandles.Remove(Handle);
	}
	
	if (IsValid(Controller))
	{
		if (Controller->GetPawn())
		{
			UE_LOG(LogGunsmith, Error, TEXT("Unable to respawn Controller %s as the pawn still exists. Make sure it has been destroyed before this point."), *Controller->GetName());
		}
					
		RestartPlayer(Controller);
	}
}
