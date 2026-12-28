// Copyright Kraken Party Limited. All Rights Reserved.

#include "Game/Replay/GunsmithReplayGameMode.h"

#include "Game/Replay/GunsmithReplayPawn.h"
#include "Game/Replay/GunsmithReplayPlayerController.h"

AGunsmithReplayGameMode::AGunsmithReplayGameMode()
{
	DefaultPawnClass = AGunsmithReplayPawn::StaticClass();
	PlayerControllerClass = AGunsmithReplayPlayerController::StaticClass();
	HUDClass = nullptr;
}
