// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "Misc/EngineVersionComparison.h"

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "GunsmithMotionRecorder.h"
#include "GunsmithNetworkRecorder.h"
#include "GunsmithTestTypes.h"
#include "Misc/OutputDevice.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Templates/SubclassOf.h"

class AGameModeBase;
class UInputAction;
class ULocalPlayer;
class UWorld;
struct FGunsmithDeterminismOptions;

class FGunsmithTestLogCapture : public FOutputDevice
{
public:
	virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override;
	virtual bool CanBeUsedOnAnyThread() const override { return true; }
	virtual bool CanBeUsedOnMultipleThreads() const override { return true; }
	
	void Reset();
	TArray<FString> GetDeterminismLines() const;
	int32 GetNumDeterminismLines() const;
	
	// Writes every line in the order it was logged, with its time and engine frame
	void WriteTimeline(const FString& Directory) const;
	void GetProblems(int32& OutWarnings, int32& OutErrors, TArray<FString>& OutProblems) const;

private:
	static constexpr int32 MaxProblems = 30;
	
	mutable FCriticalSection Lock;
	TArray<FString> DeterminismLines;
	TArray<TPair<double, uint64>> DeterminismLineTimes;
	TArray<FString> Problems;
	int32 NumWarnings = 0;
	int32 NumErrors = 0;
};

struct FGunsmithTestStartParams
{
	FString Map;
	TSubclassOf<AGameModeBase> GameMode;
	EPlayNetMode NetMode = PIE_ListenServer;
	int32 NumPlayers = 2;
	FString EmulationProfile;
	int32 MinLatency = 0;
	int32 MaxLatency = 0;
	int32 PacketLoss = 0;
	int32 LostInputFrames = 0;
	int32 LostInputPeriod = 60;
	// 0 uses the project settings
	int32 SimulationRate = 0;
	int32 NumBots = 0;
	bool bUpdateAnimations = true;
	bool bLimitBandwidth = true;
	float TimeDilation = 1.0f;
	int32 DeterminismLogLevel = 1;
	float WarmupSeconds = 2.0f;
};

enum class EGunsmithTestPhase : uint8
{
	Idle,
	Starting,
	WaitingForPlayers,
	Running,
	Stopping,
	Finished
};

struct FGunsmithTestStepState
{
	FGunsmithTestInputStep Step;
	TWeakObjectPtr<ULocalPlayer> LocalPlayer;
	TWeakObjectPtr<const UInputAction> Action;
	uint64 StartFrame = 0;
	bool bStarted = false;
	bool bFinished = false;
};

class FGunsmithTestSession
{
public:
	static FGunsmithTestSession& Get();
	static void Shutdown();
	
	~FGunsmithTestSession();
	
	bool Start(const FGunsmithTestStartParams& Params, FString& OutError);
	bool RunScript(const TArray<FGunsmithTestInputStep>& InSteps, float InStopAfterSeconds, FString& OutError);
	bool Stop(FString& OutError);
	FGunsmithTestSessionStatus GetStatus() const;
	FGunsmithDeterminismReport BuildReport(const FGunsmithDeterminismOptions& Options);
	TArray<FGunsmithAnimationDifference> BuildAnimationReport(int32 MaxDifferences, const FString& Filter, int32 FirstFrame);
	TArray<FGunsmithMotionSummary> BuildMotionReport(float MaxPositionJump, float MaxRotationJump);
	FGunsmithNetworkReport BuildNetworkReport() const;

private:
	static constexpr double PlayerTimeoutSeconds = 60.0;
	static constexpr uint64 NameRefreshInterval = 10;
	static constexpr double ProjectileTimeoutSeconds = 10.0;
	// Gives the effects of the last projectile time to reach every client
	static constexpr double ProjectileSettleSeconds = 0.5;
	static constexpr int32 NumBotsPerRow = 10;
	static constexpr float BotSpacing = 200.0f;
	
	bool Tick(float DeltaTime);
	void UpdateScript();
	bool StartStep(FGunsmithTestStepState& State, FString& OutError);
	void StopStep(FGunsmithTestStepState& State);
	void StopAllSteps();
	bool HaveProjectilesSettled(double GameTime);
	bool ArePlayersReady() const;
	void RefreshActorNames();
	void SpawnBots(UWorld* ServerWorld);
	static void StopAnimations();
	void SetPhase(EGunsmithTestPhase NewPhase);
	void Finish(const FString& Message);
	void SetLostInputs(int32 LostFrames, int32 Period);
	void RestoreSettings();
	void AddMessage(const FString& Message);
	bool IsActive() const;
	void OnPrePIEEnded(bool bIsSimulating);
	void OnEndPIE(bool bIsSimulating);
	void OnWorldPostActorTick(UWorld* World, ELevelTick TickType, float DeltaTime);
	
	static TArray<UWorld*> GetPIEWorlds();
	static UWorld* FindPIEWorld(int32 PIEInstance);
	static UWorld* FindServerWorld();
	static const UInputAction* FindInputAction(const UObject* Owner, const FString& Name);
	static bool IsInputActionName(const FString& Name, const FString& PropertyName, const UObject* Asset);
	static const TCHAR* GetPhaseName(EGunsmithTestPhase InPhase);
	static FString GetNetModeName(const UWorld* World);
	
	static constexpr const TCHAR* OutputLogSettingsSection = TEXT("/Script/OutputLog.OutputLogSettings");
	static constexpr const TCHAR* ClearOutputLogKey = TEXT("bEnableOutputLogClearOnPIE");
	
	static TUniquePtr<FGunsmithTestSession> Instance;
	
	FGunsmithTestLogCapture LogCapture;
	FGunsmithMotionRecorder MotionRecorder;
	FGunsmithNetworkRecorder NetworkRecorder;
	FGunsmithTestStartParams StartParams;
	EGunsmithTestPhase Phase = EGunsmithTestPhase::Idle;
	TArray<FGunsmithTestStepState> Steps;
	TArray<FString> Messages;
	TMap<FString, TMap<FString, FString>> ActorNames;
	TMap<FString, TSet<FString>> LocalActors;
	FString LogDirectory;
	FTSTicker::FDelegateHandle TickerHandle;
	FDelegateHandle PrePIEEndedHandle;
	FDelegateHandle EndPIEHandle;
	FDelegateHandle WorldPostActorTickHandle;
	double PhaseStartRealTime = 0.0;
	double ReadyGameTime = -1.0;
	double ScriptStartGameTime = -1.0;
	float ScriptTime = 0.0f;
	float StopAfterSeconds = 0.0f;
	double ProjectileWaitStartGameTime = -1.0;
	double LastProjectileGameTime = -1.0;
	uint64 LastNameRefreshFrame = 0;
	int32 PreviousLogLevel = 0;
	bool bPreviousThrottle = true;
	float PreviousPhysicsStep = 0.0f;
	int32 PreviousFixedTickRate = 0;
	bool bPreviousFastWidgetPath = false;
	int32 PreviousDisableThrottling = 0;
	bool bPreviousClearOutputLog = false;
	bool bSettingsChanged = false;
};

#endif
