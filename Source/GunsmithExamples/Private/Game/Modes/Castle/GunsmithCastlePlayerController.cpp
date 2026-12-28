// Copyright Kraken Party Limited. All Rights Reserved.

#include "Game/Modes/Castle/GunsmithCastlePlayerController.h"

#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "Game/Modes/Castle/GunsmithCastleGameMode.h"
#include "Replay/GSReplayRecorderSubsystem.h"
#include "UI/Replay/SGunsmithReplayList.h"

void AGunsmithCastlePlayerController::BeginPlay()
{
	Super::BeginPlay();
	
	if (IsLocalController())
	{
		// The first take starts on this machine, so it doesn't need the RPC
		Client_StartTake_Implementation();
	}
}

void AGunsmithCastlePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SGunsmithReplayList::Close(this);
	
	Super::EndPlay(EndPlayReason);
}

void AGunsmithCastlePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	
	InputComponent->BindKey(RestartTakeKey, IE_Pressed, this, &AGunsmithCastlePlayerController::OnRestartTakePressed);
	InputComponent->BindKey(ReplayMarkerKey, IE_Pressed, this, &AGunsmithCastlePlayerController::OnReplayMarkerPressed);
	InputComponent->BindKey(ReplayListKey, IE_Pressed, this, &AGunsmithCastlePlayerController::OnReplayListPressed);
}

void AGunsmithCastlePlayerController::Server_RestartTake_Implementation()
{
	if (AGunsmithCastleGameMode* GameMode = GetWorld()->GetAuthGameMode<AGunsmithCastleGameMode>())
	{
		GameMode->RestartTake();
	}
}

void AGunsmithCastlePlayerController::Client_StartTake_Implementation()
{
	UGSReplayRecorderSubsystem* Recorder = GetWorld()->GetSubsystem<UGSReplayRecorderSubsystem>();
	if (Recorder && bRecordTakes)
	{
		Recorder->StartRecording(FString());
	}
}

void AGunsmithCastlePlayerController::OnRestartTakePressed()
{
	Server_RestartTake();
}

void AGunsmithCastlePlayerController::OnReplayMarkerPressed()
{
	if (UGSReplayRecorderSubsystem* Recorder = GetWorld()->GetSubsystem<UGSReplayRecorderSubsystem>())
	{
		Recorder->AddMarker(FString());
	}
}

void AGunsmithCastlePlayerController::OnReplayListPressed()
{
	SGunsmithReplayList::Toggle(this);
}
