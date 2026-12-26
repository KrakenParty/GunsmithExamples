// Copyright Kraken Party Limited. All Rights Reserved.

#include "GunsmithTestToolset.h"

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)

#include "GameFramework/GameModeBase.h"
#include "GunsmithDeterminismAnalyzer.h"
#include "GunsmithTestSession.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/PackageName.h"

FGunsmithTestSessionStatus UGunsmithTestToolset::StartTestSession(const FString& Map, const FString& NetMode, int32 NumPlayers, const FString& EmulationProfile, int32 MinLatencyMs, int32 MaxLatencyMs, int32 PacketLossPercent, int32 DeterminismLogLevel, float WarmupSeconds, const FString& GameMode, int32 LostInputFrames, int32 LostInputPeriod, int32 SimulationRate, int32 NumBots, bool bUpdateAnimations, float TimeDilation, bool bLimitBandwidth)
{
	FGunsmithTestStartParams Params;
	Params.Map = Map.TrimStartAndEnd();
	Params.NumPlayers = NumPlayers;
	Params.EmulationProfile = EmulationProfile.TrimStartAndEnd();
	Params.MinLatency = FMath::Max(MinLatencyMs, 0);
	Params.MaxLatency = FMath::Max(MaxLatencyMs, 0);
	Params.PacketLoss = FMath::Clamp(PacketLossPercent, 0, 100);
	Params.LostInputFrames = FMath::Max(LostInputFrames, 0);
	Params.LostInputPeriod = FMath::Max(LostInputPeriod, 1);
	Params.SimulationRate = FMath::Max(SimulationRate, 0);
	Params.NumBots = FMath::Max(NumBots, 0);
	Params.bUpdateAnimations = bUpdateAnimations;
	Params.TimeDilation = FMath::Clamp(TimeDilation, 0.01f, 1.0f);
	Params.bLimitBandwidth = bLimitBandwidth;
	Params.DeterminismLogLevel = DeterminismLogLevel;
	Params.WarmupSeconds = FMath::Max(WarmupSeconds, 0.0f);
	
	if (NetMode.Equals(TEXT("ListenServer"), ESearchCase::IgnoreCase))
	{
		Params.NetMode = PIE_ListenServer;
	}
	else if (NetMode.Equals(TEXT("DedicatedServer"), ESearchCase::IgnoreCase) || NetMode.Equals(TEXT("Client"), ESearchCase::IgnoreCase))
	{
		Params.NetMode = PIE_Client;
	}
	else if (NetMode.Equals(TEXT("Standalone"), ESearchCase::IgnoreCase))
	{
		Params.NetMode = PIE_Standalone;
	}
	else
	{
		RaiseError(FString::Printf(TEXT("Unknown net mode %s. Use ListenServer, DedicatedServer or Standalone"), *NetMode));
		return FGunsmithTestSession::Get().GetStatus();
	}
	
	if (!GameMode.TrimStartAndEnd().IsEmpty())
	{
		Params.GameMode = LoadGameMode(GameMode.TrimStartAndEnd());
		if (!Params.GameMode)
		{
			RaiseError(FString::Printf(TEXT("Couldn't load the game mode %s"), *GameMode));
			return FGunsmithTestSession::Get().GetStatus();
		}
	}
	
	FString Error;
	if (!FGunsmithTestSession::Get().Start(Params, Error))
	{
		RaiseError(Error);
	}
	
	return FGunsmithTestSession::Get().GetStatus();
}

FGunsmithTestSessionStatus UGunsmithTestToolset::RunInputScript(const TArray<FGunsmithTestInputStep>& Steps, float StopAfterSeconds)
{
	FString Error;
	if (!FGunsmithTestSession::Get().RunScript(Steps, StopAfterSeconds, Error))
	{
		RaiseError(Error);
	}
	
	return FGunsmithTestSession::Get().GetStatus();
}

FGunsmithTestSessionStatus UGunsmithTestToolset::GetTestSessionStatus()
{
	return FGunsmithTestSession::Get().GetStatus();
}

FGunsmithTestSessionStatus UGunsmithTestToolset::StopTestSession()
{
	FString Error;
	if (!FGunsmithTestSession::Get().Stop(Error))
	{
		RaiseError(Error);
	}
	
	return FGunsmithTestSession::Get().GetStatus();
}

FGunsmithDeterminismReport UGunsmithTestToolset::GetDeterminismReport(int32 MaxDivergences, const FString& SkipStages, const FString& IgnoreFields)
{
	return FGunsmithTestSession::Get().BuildReport(FGunsmithDeterminismAnalyzer::MakeOptions(MaxDivergences, SkipStages, IgnoreFields));
}

TArray<FGunsmithAnimationDifference> UGunsmithTestToolset::GetAnimationReport(int32 MaxDifferences, const FString& Filter, int32 FirstFrame)
{
	return FGunsmithTestSession::Get().BuildAnimationReport(MaxDifferences, Filter, FirstFrame);
}

TArray<FGunsmithMotionSummary> UGunsmithTestToolset::GetMotionReport(float MaxPositionJump, float MaxRotationJump)
{
	return FGunsmithTestSession::Get().BuildMotionReport(MaxPositionJump, MaxRotationJump);
}

FGunsmithNetworkReport UGunsmithTestToolset::GetNetworkReport()
{
	return FGunsmithTestSession::Get().BuildNetworkReport();
}

void UGunsmithTestToolset::RaiseError(const FString& Message)
{
	UKismetSystemLibrary::RaiseScriptError(Message);
}

TSubclassOf<AGameModeBase> UGunsmithTestToolset::LoadGameMode(const FString& Path)
{
	UClass* Class = LoadObject<UClass>(nullptr, *Path);
	if (!Class)
	{
		// A Blueprint's generated class has the asset's path with a _C suffix
		const FString PackagePath = FPackageName::ObjectPathToPackageName(Path);
		Class = LoadObject<UClass>(nullptr, *FString::Printf(TEXT("%s.%s_C"), *PackagePath, *FPackageName::GetShortName(PackagePath)));
	}
	
	return Class && Class->IsChildOf<AGameModeBase>() ? Class : nullptr;
}

#endif
