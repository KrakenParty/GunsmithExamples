// Copyright Kraken Party Limited. All Rights Reserved.

#include "Game/Modes/Castle/GunsmithCastlePhysicsSubsystem.h"

#include "Engine/World.h"
#include "Game/Modes/Castle/GunsmithCastleGameMode.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"

bool UGunsmithCastlePhysicsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	const AWorldSettings* WorldSettings = World ? World->GetWorldSettings() : nullptr;
	return Super::ShouldCreateSubsystem(Outer) && WorldSettings && WorldSettings->DefaultGameMode && WorldSettings->DefaultGameMode->IsChildOf<AGunsmithCastleGameMode>();
}

void UGunsmithCastlePhysicsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	
	SetUsesCastleSettings(true);
}

void UGunsmithCastlePhysicsSubsystem::Deinitialize()
{
	SetUsesCastleSettings(false);
	
	Super::Deinitialize();
}

bool UGunsmithCastlePhysicsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UGunsmithCastlePhysicsSubsystem::SetUsesCastleSettings(bool bUsesCastleSettings)
{
	// PIE can have a world for every player, and they all share the same settings
	static int32 NumWorlds = 0;
	NumWorlds += bUsesCastleSettings ? 1 : -1;
	if (NumWorlds != (bUsesCastleSettings ? 1 : 0))
	{
		return;
	}
	
	const TPair<const TCHAR*, float> Settings[] =
	{
		// One hit can wake hundreds of stones, which makes each resim too slow for clients to run them often
		{ TEXT("p.Resim.CooldownFrames"), 5.0f },
		// Lets a rocket that arrives late be resimulated from its launch, even if a resim has already run from a later step
		{ TEXT("p.Resim.AllowRewindToResimulatedFrames.OverlapPercent"), 3.0f },
		// Searching a large pile for a step where every stone has a state from the server is slow
		{ TEXT("p.Resim.ResimFrameValidation"), 2.0f },
		// Lets stones that have stopped sleep while others in the same pile still move. Only hard hits wake them, or each explosion slowly brings down the whole castle.
		// The server and clients must use the same values
		{ TEXT("p.Chaos.Solver.Sleep.PartialIslandSleep"), 1.0f },
		{ TEXT("p.Chaos.Solver.Sleep.PartialIslandSleep.MinimumMotionlessRatio"), 0.0f },
		{ TEXT("p.Chaos.Solver.Sleep.PartialIslandSleep.PostStepWakeThreshold"), 5000.0f },
		{ TEXT("p.Chaos.Solver.Sleep.PartialIslandSleep.LinearWakeThresholdMultiplier"), 200.0f },
		{ TEXT("p.Chaos.Solver.Sleep.PartialIslandSleep.AngularWakeThresholdMultiplier"), 200.0f },
		{ TEXT("p.Chaos.Solver.Sleep.PartialIslandSleep.MomentumPropagation"), 0.0f },
		// Partial sleep can crash with this on, as Unreal wakes contacts on several threads without a lock
		{ TEXT("p.Chaos.Bugs.ActivateWakingConstraints"), 0.0f }
	};
	
	for (const TPair<const TCHAR*, float>& Setting : Settings)
	{
		IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Setting.Key);
		if (!Variable)
		{
			continue;
		}
		
		if (bUsesCastleSettings)
		{
			Variable->Set(Setting.Value, ECVF_SetByCode);
		}
		else
		{
			Variable->Unset(ECVF_SetByCode);
		}
	}
}
