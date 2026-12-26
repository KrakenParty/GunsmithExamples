// Copyright Kraken Party Limited. All Rights Reserved.

#include "GunsmithTestSession.h"

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)

#include "Components/SkeletalMeshComponent.h"
#include "Debug/GSDeterminismLog.h"
#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "Editor/EditorPerformanceSettings.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GunsmithDeterminismAnalyzer.h"
#include "GunsmithMoverCharacter.h"
#include "HAL/IConsoleManager.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Net/Iris/ReplicationSystem/EngineReplicationBridge.h"
#include "Net/Iris/ReplicationSystem/ReplicationSystemUtil.h"
#include "NetworkPredictionSettings.h"
#include "PhysicsEngine/PhysicsSettings.h"
#include "PlayInEditorDataTypes.h"
#include "World/GSWorldStateSubsystem.h"

TUniquePtr<FGunsmithTestSession> FGunsmithTestSession::Instance;

void FGunsmithTestLogCapture::Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category)
{
	if (Category == LogGunsmithDeterminism.GetCategoryName())
	{
		FScopeLock ScopeLock(&Lock);
		DeterminismLines.Emplace(Message);
		DeterminismLineTimes.Emplace(FPlatformTime::Seconds(), GFrameCounter);
		return;
	}
	
	const ELogVerbosity::Type Level = static_cast<ELogVerbosity::Type>(Verbosity & ELogVerbosity::VerbosityMask);
	if (Level != ELogVerbosity::Warning && Level != ELogVerbosity::Error && Level != ELogVerbosity::Fatal)
	{
		return;
	}
	
	FScopeLock ScopeLock(&Lock);
	(Level == ELogVerbosity::Warning ? NumWarnings : NumErrors)++;
	if (Problems.Num() < MaxProblems)
	{
		Problems.AddUnique(FString::Printf(TEXT("%s: %s"), *Category.ToString(), Message));
	}
}

void FGunsmithTestLogCapture::Reset()
{
	FScopeLock ScopeLock(&Lock);
	DeterminismLines.Reset();
	DeterminismLineTimes.Reset();
	Problems.Reset();
	NumWarnings = 0;
	NumErrors = 0;
}

TArray<FString> FGunsmithTestLogCapture::GetDeterminismLines() const
{
	FScopeLock ScopeLock(&Lock);
	return DeterminismLines;
}

int32 FGunsmithTestLogCapture::GetNumDeterminismLines() const
{
	FScopeLock ScopeLock(&Lock);
	return DeterminismLines.Num();
}

void FGunsmithTestLogCapture::WriteTimeline(const FString& Directory) const
{
	FScopeLock ScopeLock(&Lock);
	if (DeterminismLines.IsEmpty())
	{
		return;
	}
	
	const FDateTime Now = FDateTime::Now();
	const double Seconds = FPlatformTime::Seconds();
	
	TArray<FString> Lines;
	Lines.Reserve(DeterminismLines.Num());
	for (int32 Index = 0; Index < DeterminismLines.Num(); Index++)
	{
		const TPair<double, uint64>& Time = DeterminismLineTimes[Index];
		const FDateTime Date = Now - FTimespan::FromSeconds(Seconds - Time.Key);
		Lines.Add(FString::Printf(TEXT("[%s][%3llu]%s: %s"), *Date.ToString(TEXT("%Y.%m.%d-%H.%M.%S:%s")), Time.Value % 1000, *LogGunsmithDeterminism.GetCategoryName().ToString(), *DeterminismLines[Index]));
	}
	
	FFileHelper::SaveStringArrayToFile(Lines, *FPaths::Combine(Directory, TEXT("Timeline.log")));
}

void FGunsmithTestLogCapture::GetProblems(int32& OutWarnings, int32& OutErrors, TArray<FString>& OutProblems) const
{
	FScopeLock ScopeLock(&Lock);
	OutWarnings = NumWarnings;
	OutErrors = NumErrors;
	OutProblems = Problems;
}

FGunsmithTestSession& FGunsmithTestSession::Get()
{
	if (!Instance)
	{
		Instance = MakeUnique<FGunsmithTestSession>();
	}
	
	return *Instance;
}

void FGunsmithTestSession::Shutdown()
{
	Instance.Reset();
}

FGunsmithTestSession::~FGunsmithTestSession()
{
	if (IsActive())
	{
		Finish(FString());
	}
}

bool FGunsmithTestSession::Start(const FGunsmithTestStartParams& Params, FString& OutError)
{
	if (!GEditor)
	{
		OutError = TEXT("The editor isn't available");
		return false;
	}
	
	if (IsActive() || GEditor->IsPlaySessionInProgress())
	{
		OutError = TEXT("A play session is already running. Stop it with StopTestSession first");
		return false;
	}
	
	if (!Params.Map.IsEmpty() && !FPackageName::DoesPackageExist(Params.Map))
	{
		OutError = FString::Printf(TEXT("Couldn't find the map %s. Pass its package path, e.g. /Game/Maps/Tests/L_TestGym_HitResponse"), *Params.Map);
		return false;
	}
	
	ULevelEditorPlaySettings* PlaySettings = DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
	PlaySettings->SetPlayNetMode(Params.NetMode);
	PlaySettings->SetPlayNumberOfClients(FMath::Max(Params.NumPlayers, 1));
	PlaySettings->SetRunUnderOneProcess(true);
	PlaySettings->bLaunchSeparateServer = false;
	
	FLevelEditorPlayNetworkEmulationSettings& Emulation = PlaySettings->NetworkEmulationSettings;
	Emulation.bIsNetworkEmulationEnabled = !Params.EmulationProfile.IsEmpty() || Params.MaxLatency > 0 || Params.PacketLoss > 0;
	Emulation.EmulationTarget = NetworkEmulationTarget::Client;
	Emulation.CurrentProfile = Params.EmulationProfile.IsEmpty() ? TEXT("Custom") : Params.EmulationProfile;
	Emulation.OutPackets.MinLatency = FMath::Min(Params.MinLatency, Params.MaxLatency);
	Emulation.OutPackets.MaxLatency = Params.MaxLatency;
	Emulation.OutPackets.PacketLossPercentage = Params.PacketLoss;
	Emulation.InPackets = Emulation.OutPackets;
	
	FRequestPlaySessionParams PlayParams;
	PlayParams.WorldType = EPlaySessionWorldType::PlayInEditor;
	PlayParams.SessionDestination = EPlaySessionDestinationType::InProcess;
	PlayParams.EditorPlaySettings = PlaySettings;
	PlayParams.GlobalMapOverride = Params.Map;
	PlayParams.GameModeOverride = Params.GameMode;
	
	StartParams = Params;
	Steps.Reset();
	Messages.Reset();
	ActorNames.Reset();
	LocalActors.Reset();
	LogCapture.Reset();
	MotionRecorder.Reset();
	NetworkRecorder.Reset();
	ReadyGameTime = -1.0;
	ScriptStartGameTime = -1.0;
	ScriptTime = 0.0f;
	StopAfterSeconds = 0.0f;
	ProjectileWaitStartGameTime = -1.0;
	LogDirectory = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Gunsmith"), TEXT("Tests"), FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S"))));
	
	if (IConsoleVariable* LogLevelVariable = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunsmith.Debug.DeterminismLog")))
	{
		PreviousLogLevel = LogLevelVariable->GetInt();
		LogLevelVariable->Set(Params.DeterminismLogLevel, ECVF_SetByConsole);
	}
	
	// Otherwise the session slows down whenever another window is in front
	UEditorPerformanceSettings* PerformanceSettings = GetMutableDefault<UEditorPerformanceSettings>();
	bPreviousThrottle = PerformanceSettings->bThrottleCPUWhenNotForeground;
	PerformanceSettings->bThrottleCPUWhenNotForeground = false;
	
	// Each world reads these when it's created
	UPhysicsSettings* PhysicsSettings = GetMutableDefault<UPhysicsSettings>();
	FNetworkPredictionSettings& PredictionSettings = GetMutableDefault<UNetworkPredictionSettingsObject>()->Settings;
	PreviousPhysicsStep = PhysicsSettings->AsyncFixedTimeStepSize;
	PreviousFixedTickRate = PredictionSettings.FixedTickFrameRate;
	if (Params.SimulationRate > 0)
	{
		PhysicsSettings->AsyncFixedTimeStepSize = 1.0f / Params.SimulationRate;
		PredictionSettings.FixedTickFrameRate = Params.SimulationRate;
	}
	
	// Otherwise every frame searches the whole editor UI for each game viewport, which gets slower with every session
	if (IConsoleVariable* FastWidgetPathVariable = IConsoleManager::Get().FindConsoleVariable(TEXT("Slate.EnableFastWidgetPath")))
	{
		bPreviousFastWidgetPath = FastWidgetPathVariable->GetBool();
		FastWidgetPathVariable->Set(true, ECVF_SetByConsole);
	}
	
	if (IConsoleVariable* DisableThrottlingVariable = IConsoleManager::Get().FindConsoleVariable(TEXT("net.DisableBandwithThrottling")))
	{
		PreviousDisableThrottling = DisableThrottlingVariable->GetInt();
		DisableThrottlingVariable->Set(Params.bLimitBandwidth ? PreviousDisableThrottling : 1, ECVF_SetByConsole);
	}
	
	// Otherwise the output log keeps the lines of every session, and drawing them slows down each one after it
	bPreviousClearOutputLog = false;
	GConfig->GetBool(OutputLogSettingsSection, ClearOutputLogKey, bPreviousClearOutputLog, GEditorPerProjectIni);
	GConfig->SetBool(OutputLogSettingsSection, ClearOutputLogKey, true, GEditorPerProjectIni);
	
	bSettingsChanged = true;
	
	GLog->AddOutputDevice(&LogCapture);
	FGSDeterminismLog::SetOutputDevice(&LogCapture);
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FGunsmithTestSession::Tick));
	PrePIEEndedHandle = FEditorDelegates::PrePIEEnded.AddRaw(this, &FGunsmithTestSession::OnPrePIEEnded);
	EndPIEHandle = FEditorDelegates::EndPIE.AddRaw(this, &FGunsmithTestSession::OnEndPIE);
	WorldPostActorTickHandle = FWorldDelegates::OnWorldPostActorTick.AddRaw(this, &FGunsmithTestSession::OnWorldPostActorTick);
	
	SetPhase(EGunsmithTestPhase::Starting);
	GEditor->RequestPlaySession(PlayParams);
	return true;
}

bool FGunsmithTestSession::RunScript(const TArray<FGunsmithTestInputStep>& InSteps, float InStopAfterSeconds, FString& OutError)
{
	if (!IsActive() || Phase == EGunsmithTestPhase::Stopping)
	{
		OutError = TEXT("No test session is running. Start one with StartTestSession");
		return false;
	}
	
	StopAllSteps();
	Steps.Reset();
	for (const FGunsmithTestInputStep& Step : InSteps)
	{
		Steps.AddDefaulted_GetRef().Step = Step;
	}
	
	StopAfterSeconds = FMath::Max(InStopAfterSeconds, 0.0f);
	ProjectileWaitStartGameTime = -1.0;
	ScriptTime = 0.0f;
	
	// A script given before the players are ready starts when the session starts running
	const UWorld* ServerWorld = Phase == EGunsmithTestPhase::Running ? FindServerWorld() : nullptr;
	ScriptStartGameTime = ServerWorld ? ServerWorld->GetTimeSeconds() : -1.0;
	return true;
}

bool FGunsmithTestSession::Stop(FString& OutError)
{
	if (!IsActive())
	{
		OutError = TEXT("No test session is running");
		return false;
	}
	
	if (Phase == EGunsmithTestPhase::Stopping)
	{
		return true;
	}
	
	StopAllSteps();
	RefreshActorNames();
	
	if (GEditor->IsPlayingSessionInEditor())
	{
		SetPhase(EGunsmithTestPhase::Stopping);
		GEditor->RequestEndPlayMap();
	}
	else
	{
		GEditor->CancelRequestPlaySession();
		Finish(TEXT("Stopped before Play In Editor started"));
	}
	
	return true;
}

FGunsmithTestSessionStatus FGunsmithTestSession::GetStatus() const
{
	FGunsmithTestSessionStatus Status;
	Status.Phase = GetPhaseName(Phase);
	Status.Messages = Messages;
	Status.ScriptTime = ScriptTime;
	Status.StepsTotal = Steps.Num();
	Status.bScriptFinished = Steps.Num() > 0;
	Status.StopAfterSeconds = StopAfterSeconds;
	Status.DeterminismLines = LogCapture.GetNumDeterminismLines();
	Status.LogDirectory = LogDirectory;
	LogCapture.GetProblems(Status.Warnings, Status.Errors, Status.Problems);
	
	for (const FGunsmithTestStepState& State : Steps)
	{
		Status.StepsStarted += State.bStarted ? 1 : 0;
		Status.bScriptFinished &= State.bFinished;
	}
	
	for (UWorld* World : GetPIEWorlds())
	{
		FGunsmithTestWorldInfo& WorldInfo = Status.Worlds.AddDefaulted_GetRef();
		WorldInfo.Instance = World->GetOutermost()->GetPIEInstanceID();
		WorldInfo.Net = FGSDeterminismLog::GetNetName(World);
		WorldInfo.NetMode = GetNetModeName(World);
		WorldInfo.GameTime = World->GetTimeSeconds();
		WorldInfo.NumPlayers = World->GetNumPlayerControllers();
		
		if (const UGSWorldStateSubsystem* WorldState = World->GetSubsystem<UGSWorldStateSubsystem>())
		{
			WorldInfo.ServerFrame = WorldState->GetCurrentSimulationFrameIndex().ServerFrame;
		}
		
		const APlayerController* LocalController = GEngine->GetFirstLocalPlayerController(World);
		WorldInfo.LocalPawn = LocalController && LocalController->GetPawn() ? LocalController->GetPawn()->GetName() : FString();
	}
	
	return Status;
}

FGunsmithDeterminismReport FGunsmithTestSession::BuildReport(const FGunsmithDeterminismOptions& Options)
{
	RefreshActorNames();
	
	TArray<FGunsmithDeterminismEntry> Entries;
	FGunsmithDeterminismAnalyzer::ParseLines(LogCapture.GetDeterminismLines(), ActorNames, Entries);
	
	FGunsmithDeterminismOptions ReportOptions = Options;
	ReportOptions.LocalActors = LocalActors;
	
	FGunsmithDeterminismReport Report = FGunsmithDeterminismAnalyzer::Compare(Entries, ReportOptions);
	if (!LogDirectory.IsEmpty() && Entries.Num() > 0)
	{
		FGunsmithDeterminismAnalyzer::WriteLogs(Entries, LogDirectory);
		Report.LogDirectory = LogDirectory;
	}
	
	return Report;
}

TArray<FGunsmithAnimationDifference> FGunsmithTestSession::BuildAnimationReport(int32 MaxDifferences, const FString& Filter, int32 FirstFrame)
{
	RefreshActorNames();
	
	TArray<FGunsmithDeterminismEntry> Entries;
	FGunsmithDeterminismAnalyzer::ParseLines(LogCapture.GetDeterminismLines(), ActorNames, Entries);
	return FGunsmithDeterminismAnalyzer::CompareAnimation(Entries, MaxDifferences, Filter, FirstFrame);
}

TArray<FGunsmithMotionSummary> FGunsmithTestSession::BuildMotionReport(float MaxPositionJump, float MaxRotationJump)
{
	RefreshActorNames();
	
	if (!LogDirectory.IsEmpty())
	{
		MotionRecorder.WriteSamples(LogDirectory, ActorNames);
	}
	
	return MotionRecorder.Summarize(MaxPositionJump, MaxRotationJump, ActorNames);
}

FGunsmithNetworkReport FGunsmithTestSession::BuildNetworkReport() const
{
	return NetworkRecorder.Summarize();
}

bool FGunsmithTestSession::Tick(float DeltaTime)
{
	UWorld* ServerWorld = FindServerWorld();
	if (ServerWorld && ScriptStartGameTime >= 0.0)
	{
		ScriptTime = static_cast<float>(ServerWorld->GetTimeSeconds() - ScriptStartGameTime);
	}
	
	if ((Phase == EGunsmithTestPhase::WaitingForPlayers || Phase == EGunsmithTestPhase::Running) && GFrameCounter - LastNameRefreshFrame >= NameRefreshInterval)
	{
		RefreshActorNames();
	}
	
	if (!StartParams.bUpdateAnimations)
	{
		StopAnimations();
	}
	
	const double PhaseRealTime = FPlatformTime::Seconds() - PhaseStartRealTime;
	switch (Phase)
	{
	case EGunsmithTestPhase::Starting:
		if (GEditor->IsPlayingSessionInEditor() && GetPIEWorlds().Num() > 0)
		{
			SetPhase(EGunsmithTestPhase::WaitingForPlayers);
		}
		else if (!GEditor->IsPlaySessionInProgress())
		{
			Finish(TEXT("Play In Editor didn't start, check the output log"));
		}
		break;
	
	case EGunsmithTestPhase::WaitingForPlayers:
		if (ReadyGameTime < 0.0 && (ArePlayersReady() || PhaseRealTime > PlayerTimeoutSeconds))
		{
			if (PhaseRealTime > PlayerTimeoutSeconds)
			{
				AddMessage(FString::Printf(TEXT("Not every player had a pawn after %.0f seconds, running anyway"), PlayerTimeoutSeconds));
			}
			
			ReadyGameTime = ServerWorld ? ServerWorld->GetTimeSeconds() : 0.0;
			SpawnBots(ServerWorld);
		}
		
		if (ReadyGameTime >= 0.0 && (!ServerWorld || ServerWorld->GetTimeSeconds() - ReadyGameTime >= StartParams.WarmupSeconds))
		{
			SetPhase(EGunsmithTestPhase::Running);
			SetLostInputs(StartParams.LostInputFrames, StartParams.LostInputPeriod);
			ScriptStartGameTime = ServerWorld ? ServerWorld->GetTimeSeconds() : 0.0;
			ScriptTime = 0.0f;
			
			for (const UWorld* World : GetPIEWorlds())
			{
				UGameplayStatics::SetGlobalTimeDilation(World, StartParams.TimeDilation);
			}
		}
		break;
	
	case EGunsmithTestPhase::Running:
		NetworkRecorder.RecordFrame(ServerWorld);
		if (StopAfterSeconds <= 0.0f || ScriptTime < StopAfterSeconds)
		{
			UpdateScript();
		}
		else if (!ServerWorld || HaveProjectilesSettled(ServerWorld->GetTimeSeconds()))
		{
			FString Error;
			Stop(Error);
		}
		break;
	
	case EGunsmithTestPhase::Stopping:
		if (!GEditor->IsPlaySessionInProgress())
		{
			Finish(FString());
		}
		break;
	
	default:
		break;
	}
	
	return true;
}

void FGunsmithTestSession::UpdateScript()
{
	for (FGunsmithTestStepState& State : Steps)
	{
		if (State.bFinished)
		{
			continue;
		}
		
		if (!State.bStarted)
		{
			if (ScriptTime < State.Step.Time)
			{
				continue;
			}
			
			State.bStarted = true;
			
			FString Error;
			if (!StartStep(State, Error))
			{
				AddMessage(FString::Printf(TEXT("Step at %.2fs on instance %d: %s"), State.Step.Time, State.Step.Instance, *Error));
				State.bFinished = true;
				continue;
			}
		}
		
		// Held for its duration, and for at least one input frame
		if (ScriptTime >= State.Step.Time + State.Step.Duration && GFrameCounter > State.StartFrame + 1)
		{
			StopStep(State);
		}
	}
}

bool FGunsmithTestSession::StartStep(FGunsmithTestStepState& State, FString& OutError)
{
	UWorld* World = FindPIEWorld(State.Step.Instance);
	if (!World)
	{
		OutError = TEXT("there's no PIE world with this instance, GetTestSessionStatus lists them");
		return false;
	}
	
	State.StartFrame = GFrameCounter;
	
	if (!State.Step.Command.IsEmpty())
	{
		GEngine->Exec(World, *State.Step.Command);
	}
	
	if (State.Step.Action.IsEmpty())
	{
		return true;
	}
	
	APlayerController* LocalController = GEngine->GetFirstLocalPlayerController(World);
	ULocalPlayer* LocalPlayer = LocalController ? LocalController->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer);
	if (!InputSubsystem)
	{
		OutError = TEXT("the world has no local player using Enhanced Input");
		return false;
	}
	
	const UInputAction* Action = FindInputAction(LocalController->GetPawn(), State.Step.Action);
	Action = Action ? Action : FindInputAction(LocalController, State.Step.Action);
	if (!Action)
	{
		OutError = FString::Printf(TEXT("couldn't find the input action %s on the local pawn or controller. Use its asset name (IA_Fire), the name without IA_ or the property holding it (FireAction)"), *State.Step.Action);
		return false;
	}
	
	State.LocalPlayer = LocalPlayer;
	State.Action = Action;
	InputSubsystem->StartContinuousInputInjectionForAction(Action, FInputActionValue(Action->ValueType, State.Step.Value), TArray<UInputModifier*>(), TArray<UInputTrigger*>());
	return true;
}

void FGunsmithTestSession::StopStep(FGunsmithTestStepState& State)
{
	State.bFinished = true;
	
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(State.LocalPlayer.Get());
	if (InputSubsystem && State.Action.IsValid())
	{
		InputSubsystem->StopContinuousInputInjectionForAction(State.Action.Get());
	}
}

void FGunsmithTestSession::StopAllSteps()
{
	for (FGunsmithTestStepState& State : Steps)
	{
		if (State.bStarted && !State.bFinished)
		{
			StopStep(State);
		}
	}
}

bool FGunsmithTestSession::HaveProjectilesSettled(double GameTime)
{
	if (ProjectileWaitStartGameTime < 0.0)
	{
		StopAllSteps();
		ProjectileWaitStartGameTime = GameTime;
		LastProjectileGameTime = GameTime;
	}
	
	int32 NumProjectiles = 0;
	for (const UWorld* World : GetPIEWorlds())
	{
		const UGSWorldStateSubsystem* WorldState = World->GetSubsystem<UGSWorldStateSubsystem>();
		NumProjectiles += WorldState ? WorldState->GetNumActiveProjectiles() : 0;
	}
	
	if (NumProjectiles > 0)
	{
		LastProjectileGameTime = GameTime;
	}
	
	if (GameTime - LastProjectileGameTime >= ProjectileSettleSeconds)
	{
		return true;
	}
	
	if (GameTime - ProjectileWaitStartGameTime < ProjectileTimeoutSeconds)
	{
		return false;
	}
	
	AddMessage(FString::Printf(TEXT("Projectiles were still being simulated %.0f seconds after the script ended, stopping anyway"), ProjectileTimeoutSeconds));
	return true;
}

bool FGunsmithTestSession::ArePlayersReady() const
{
	const TArray<UWorld*> Worlds = GetPIEWorlds();
	const int32 NumExpectedWorlds = StartParams.NetMode == PIE_Client ? StartParams.NumPlayers + 1 : StartParams.NumPlayers;
	if (Worlds.Num() < NumExpectedWorlds)
	{
		return false;
	}
	
	for (const UWorld* World : Worlds)
	{
		if (!World->HasBegunPlay())
		{
			return false;
		}
		
		const APlayerController* LocalController = World->GetNetMode() != NM_DedicatedServer ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
		if (World->GetNetMode() != NM_DedicatedServer && (!LocalController || !LocalController->GetPawn()))
		{
			return false;
		}
	}
	
	const UWorld* ServerWorld = FindServerWorld();
	if (!ServerWorld || StartParams.NetMode == PIE_Standalone)
	{
		return true;
	}
	
	int32 NumPlayersWithPawns = 0;
	for (FConstPlayerControllerIterator It = ServerWorld->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PlayerController = It->Get();
		NumPlayersWithPawns += PlayerController && PlayerController->GetPawn() ? 1 : 0;
	}
	
	return NumPlayersWithPawns >= StartParams.NumPlayers;
}

void FGunsmithTestSession::SpawnBots(UWorld* ServerWorld)
{
	if (!ServerWorld || StartParams.NumBots <= 0)
	{
		return;
	}
	
	const APlayerController* PlayerController = ServerWorld->GetFirstPlayerController();
	const AGunsmithMoverCharacter* Player = PlayerController ? Cast<AGunsmithMoverCharacter>(PlayerController->GetPawn()) : nullptr;
	if (!Player)
	{
		AddMessage(TEXT("Bots couldn't be spawned, as the first player isn't a GunsmithMoverCharacter"));
		return;
	}
	
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	
	int32 NumSpawned = 0;
	for (int32 Index = 0; Index < StartParams.NumBots; Index++)
	{
		const float Row = static_cast<float>(Index / NumBotsPerRow) + 1.5f;
		const float Column = static_cast<float>(Index % NumBotsPerRow) - (NumBotsPerRow - 1) * 0.5f;
		const FVector Location = Player->GetActorLocation() + FVector(Row, Column, 0.0f) * BotSpacing;
		if (AGunsmithMoverCharacter* Bot = ServerWorld->SpawnActor<AGunsmithMoverCharacter>(Player->GetClass(), Location, FRotator::ZeroRotator, SpawnParams))
		{
			Bot->SpawnDefaultController();
			Bot->EnableDebugMovement(1);
			NumSpawned++;
		}
	}
	
	if (NumSpawned < StartParams.NumBots)
	{
		AddMessage(FString::Printf(TEXT("Only %d of %d bots were spawned"), NumSpawned, StartParams.NumBots));
	}
}

void FGunsmithTestSession::StopAnimations()
{
	for (UWorld* World : GetPIEWorlds())
	{
		for (TActorIterator<AGunsmithMoverCharacter> It(World); It; ++It)
		{
			It->ForEachComponent<USkeletalMeshComponent>(false, [](USkeletalMeshComponent* Mesh) { Mesh->SetComponentTickEnabled(false); });
		}
	}
}

void FGunsmithTestSession::RefreshActorNames()
{
	LastNameRefreshFrame = GFrameCounter;
	
	for (UWorld* World : GetPIEWorlds())
	{
		const FString Net = FGSDeterminismLog::GetNetName(World);
		TMap<FString, FString>& Names = ActorNames.FindOrAdd(Net);
		const UNetDriver* NetDriver = World->GetNetDriver();
		const APlayerController* LocalController = GEngine->GetFirstLocalPlayerController(World);
		const APawn* LocalPawn = LocalController ? LocalController->GetPawn() : nullptr;
		
		// Actors spawned at runtime can have different names in each world
		TMap<const UClass*, TArray<const AActor*>> UnnamedActors;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			const AActor* Actor = *It;
			if (!Actor->GetIsReplicated() || Actor->IsNetStartupActor())
			{
				UnnamedActors.FindOrAdd(Actor->GetClass()).Add(Actor);
				continue;
			}
			
			FString SharedName;
			const APawn* Pawn = Cast<APawn>(Actor);
			if (Pawn && Pawn->GetPlayerState())
			{
				SharedName = FString::Printf(TEXT("%s@P%d"), *Actor->GetClass()->GetName(), Pawn->GetPlayerState()->GetPlayerId());
			}
			else if (const UEngineReplicationBridge* ReplicationBridge = UE::Net::FReplicationSystemUtil::GetActorReplicationBridge(Actor))
			{
				const UE::Net::FNetRefHandle RefHandle = ReplicationBridge->GetReplicatedRefHandle(Actor);
				if (RefHandle.IsValid())
				{
					SharedName = FString::Printf(TEXT("%s@H%llu"), *Actor->GetClass()->GetName(), RefHandle.GetId());
				}
			}
			else if (NetDriver && NetDriver->GuidCache.IsValid())
			{
				const FNetworkGUID NetGUID = NetDriver->GuidCache->GetNetGUID(Actor);
				if (NetGUID.IsValid())
				{
					SharedName = FString::Printf(TEXT("%s@G%s"), *Actor->GetClass()->GetName(), *NetGUID.ToString());
				}
			}
			
			if (!SharedName.IsEmpty())
			{
				Names.Add(Actor->GetName(), SharedName);
				
				if (Actor == LocalPawn)
				{
					LocalActors.FindOrAdd(Net).Add(SharedName);
				}
			}
			else
			{
				UnnamedActors.FindOrAdd(Actor->GetClass()).Add(Actor);
			}
		}
		
		// The only actor of its class in each world, such as the rollback proxy, is the same actor on every side
		for (const TPair<const UClass*, TArray<const AActor*>>& ClassActors : UnnamedActors)
		{
			if (ClassActors.Value.Num() == 1)
			{
				Names.Add(ClassActors.Value[0]->GetName(), ClassActors.Key->GetName());
			}
		}
	}
}

void FGunsmithTestSession::SetPhase(EGunsmithTestPhase NewPhase)
{
	Phase = NewPhase;
	PhaseStartRealTime = FPlatformTime::Seconds();
}

void FGunsmithTestSession::Finish(const FString& Message)
{
	if (!Message.IsEmpty())
	{
		AddMessage(Message);
	}
	
	StopAllSteps();
	RestoreSettings();
	
	FGSDeterminismLog::SetOutputDevice(nullptr);
	LogCapture.WriteTimeline(LogDirectory);
	
	if (GLog)
	{
		GLog->RemoveOutputDevice(&LogCapture);
	}
	
	FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
	FEditorDelegates::PrePIEEnded.Remove(PrePIEEndedHandle);
	FEditorDelegates::EndPIE.Remove(EndPIEHandle);
	FWorldDelegates::OnWorldPostActorTick.Remove(WorldPostActorTickHandle);
	TickerHandle.Reset();
	PrePIEEndedHandle.Reset();
	EndPIEHandle.Reset();
	WorldPostActorTickHandle.Reset();
	
	SetPhase(EGunsmithTestPhase::Finished);
}

void FGunsmithTestSession::SetLostInputs(int32 LostFrames, int32 Period)
{
	IConsoleVariable* FramesVariable = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunsmith.Debug.LostInputFrames"));
	IConsoleVariable* PeriodVariable = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunsmith.Debug.LostInputPeriod"));
	if (FramesVariable && PeriodVariable)
	{
		FramesVariable->Set(LostFrames, ECVF_SetByConsole);
		PeriodVariable->Set(Period, ECVF_SetByConsole);
	}
}

void FGunsmithTestSession::RestoreSettings()
{
	if (!bSettingsChanged)
	{
		return;
	}
	
	bSettingsChanged = false;
	SetLostInputs(0, FGunsmithTestStartParams().LostInputPeriod);
	
	if (IConsoleVariable* LogLevelVariable = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunsmith.Debug.DeterminismLog")))
	{
		LogLevelVariable->Set(PreviousLogLevel, ECVF_SetByConsole);
	}
	
	if (IConsoleVariable* FastWidgetPathVariable = IConsoleManager::Get().FindConsoleVariable(TEXT("Slate.EnableFastWidgetPath")))
	{
		FastWidgetPathVariable->Set(bPreviousFastWidgetPath, ECVF_SetByConsole);
	}
	
	if (IConsoleVariable* DisableThrottlingVariable = IConsoleManager::Get().FindConsoleVariable(TEXT("net.DisableBandwithThrottling")))
	{
		DisableThrottlingVariable->Set(PreviousDisableThrottling, ECVF_SetByConsole);
	}
	
	if (GConfig)
	{
		GConfig->SetBool(OutputLogSettingsSection, ClearOutputLogKey, bPreviousClearOutputLog, GEditorPerProjectIni);
	}
	
	GetMutableDefault<UEditorPerformanceSettings>()->bThrottleCPUWhenNotForeground = bPreviousThrottle;
	GetMutableDefault<UPhysicsSettings>()->AsyncFixedTimeStepSize = PreviousPhysicsStep;
	GetMutableDefault<UNetworkPredictionSettingsObject>()->Settings.FixedTickFrameRate = PreviousFixedTickRate;
}

void FGunsmithTestSession::AddMessage(const FString& Message)
{
	Messages.Add(Message);
}

bool FGunsmithTestSession::IsActive() const
{
	return Phase != EGunsmithTestPhase::Idle && Phase != EGunsmithTestPhase::Finished;
}

void FGunsmithTestSession::OnPrePIEEnded(bool bIsSimulating)
{
	StopAllSteps();
	RefreshActorNames();
}

void FGunsmithTestSession::OnEndPIE(bool bIsSimulating)
{
	if (IsActive())
	{
		Finish(Phase == EGunsmithTestPhase::Stopping ? FString() : TEXT("Play In Editor ended before the test stopped it"));
	}
}

void FGunsmithTestSession::OnWorldPostActorTick(UWorld* World, ELevelTick TickType, float DeltaTime)
{
	if (Phase == EGunsmithTestPhase::Running && World && World->WorldType == EWorldType::PIE)
	{
		MotionRecorder.RecordFrame(World);
	}
}

TArray<UWorld*> FGunsmithTestSession::GetPIEWorlds()
{
	TArray<UWorld*> Worlds;
	if (!GEngine)
	{
		return Worlds;
	}
	
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::PIE && Context.World())
		{
			Worlds.Add(Context.World());
		}
	}
	
	Worlds.Sort([](const UWorld& Lhs, const UWorld& Rhs)
	{
		return Lhs.GetOutermost()->GetPIEInstanceID() < Rhs.GetOutermost()->GetPIEInstanceID();
	});
	
	return Worlds;
}

UWorld* FGunsmithTestSession::FindPIEWorld(int32 PIEInstance)
{
	for (UWorld* World : GetPIEWorlds())
	{
		if (World->GetOutermost()->GetPIEInstanceID() == PIEInstance)
		{
			return World;
		}
	}
	
	return nullptr;
}

UWorld* FGunsmithTestSession::FindServerWorld()
{
	for (UWorld* World : GetPIEWorlds())
	{
		if (World->GetNetMode() != NM_Client)
		{
			return World;
		}
	}
	
	return nullptr;
}

const UInputAction* FGunsmithTestSession::FindInputAction(const UObject* Owner, const FString& Name)
{
	if (!Owner)
	{
		return nullptr;
	}
	
	if (Name.StartsWith(TEXT("/")))
	{
		return LoadObject<UInputAction>(nullptr, *Name);
	}
	
	for (TFieldIterator<FProperty> It(Owner->GetClass()); It; ++It)
	{
		if (const FObjectPropertyBase* ObjectProperty = CastField<FObjectPropertyBase>(*It))
		{
			const UInputAction* Action = ObjectProperty->PropertyClass->IsChildOf<UInputAction>() ? Cast<UInputAction>(ObjectProperty->GetObjectPropertyValue_InContainer(Owner)) : nullptr;
			if (Action && IsInputActionName(Name, ObjectProperty->GetName(), Action))
			{
				return Action;
			}
		}
		else if (const FArrayProperty* ArrayProperty = CastField<FArrayProperty>(*It))
		{
			const FObjectPropertyBase* InnerProperty = CastField<FObjectPropertyBase>(ArrayProperty->Inner);
			if (!InnerProperty || !InnerProperty->PropertyClass->IsChildOf<UInputAction>())
			{
				continue;
			}
			
			FScriptArrayHelper ArrayHelper(ArrayProperty, ArrayProperty->ContainerPtrToValuePtr<void>(Owner));
			for (int32 Index = 0; Index < ArrayHelper.Num(); Index++)
			{
				const UInputAction* Action = Cast<UInputAction>(InnerProperty->GetObjectPropertyValue(ArrayHelper.GetRawPtr(Index)));
				if (Action && IsInputActionName(Name, FString(), Action))
				{
					return Action;
				}
			}
		}
	}
	
	return nullptr;
}

bool FGunsmithTestSession::IsInputActionName(const FString& Name, const FString& PropertyName, const UObject* Asset)
{
	if (!PropertyName.IsEmpty() && (PropertyName.Equals(Name, ESearchCase::IgnoreCase) || PropertyName.Equals(Name + TEXT("Action"), ESearchCase::IgnoreCase) || PropertyName.Equals(Name + TEXT("InputAction"), ESearchCase::IgnoreCase)))
	{
		return true;
	}
	
	const FString AssetName = Asset->GetName();
	return AssetName.Equals(Name, ESearchCase::IgnoreCase) || AssetName.Equals(TEXT("IA_") + Name, ESearchCase::IgnoreCase);
}

const TCHAR* FGunsmithTestSession::GetPhaseName(EGunsmithTestPhase InPhase)
{
	switch (InPhase)
	{
	case EGunsmithTestPhase::Starting:
		return TEXT("Starting");
	case EGunsmithTestPhase::WaitingForPlayers:
		return TEXT("WaitingForPlayers");
	case EGunsmithTestPhase::Running:
		return TEXT("Running");
	case EGunsmithTestPhase::Stopping:
		return TEXT("Stopping");
	case EGunsmithTestPhase::Finished:
		return TEXT("Finished");
	default:
		return TEXT("Idle");
	}
}

FString FGunsmithTestSession::GetNetModeName(const UWorld* World)
{
	switch (World->GetNetMode())
	{
	case NM_DedicatedServer:
		return TEXT("DedicatedServer");
	case NM_ListenServer:
		return TEXT("ListenServer");
	case NM_Client:
		return TEXT("Client");
	default:
		return TEXT("Standalone");
	}
}

#endif
