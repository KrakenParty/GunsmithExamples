// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "Misc/EngineVersionComparison.h"

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)

#include "CoreMinimal.h"
#include "GunsmithTestTypes.h"
#include "Templates/SubclassOf.h"
#include "ToolsetRegistry/ToolsetDefinition.h"
#include "GunsmithTestToolset.generated.h"

class AGameModeBase;

/**
 * Automated networked tests for the Gunsmith examples: start a multiplayer Play In Editor session with network emulation,
 * play a scripted input sequence on each player and compare the server and client determinism logs. A test is
 * StartTestSession, then RunInputScript with StopAfterSeconds, then GetTestSessionStatus until Phase is Finished, then
 * GetDeterminismReport. Weapons can be equipped with GSPlayInEditorToolset.EquipWeapon while the session runs.
 */
UCLASS()
class UGunsmithTestToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	/**
	 * Starts a multiplayer Play In Editor session in this editor process and returns straight away. The session reports
	 * Running and starts the input script once every player has a pawn and the warmup is over. Each player gets
	 * a window, and the editor isn't throttled while unfocused until the session ends.
	 * @param Map Optional map package to play instead of the open level, e.g. /Game/Maps/Tests/L_TestGym_HitResponse.
	 * @param NetMode ListenServer, where instance 0 is the host and a player, DedicatedServer, where instance 0 is a server
	 *   without a player and players start at instance 1, or Standalone.
	 * @param NumPlayers Players with their own window, including a listen server host.
	 * @param EmulationProfile Optional network emulation profile from the engine config, e.g. Average or Bad. Overrides the
	 *   latency and loss values.
	 * @param MinLatencyMs Lowest latency added to each client's incoming and outgoing packets, so the round trip is about double.
	 * @param MaxLatencyMs Highest added latency. 0 with no packet loss turns emulation off.
	 * @param PacketLossPercent Percentage of each client's packets dropped in each direction.
	 * @param DeterminismLogLevel Gunsmith.Debug.DeterminismLog for the session: 1 logs events, 2 also logs every projectile
	 *   and physics body each frame, 3 also logs every anim blueprint for GetAnimationReport, which is slow. The previous value comes back when the session ends.
	 * @param WarmupSeconds Server game time to wait after every player has a pawn.
	 * @param GameMode Optional game mode class or Blueprint to play with instead of the map's.
	 * @param LostInputFrames Chaos only. Frames of each client's shooting input that the server loses at the start of every
	 *   LostInputPeriod frames while the script runs. Unlike latency and packet loss, the same frames are lost every time.
	 * @param LostInputPeriod Frames from the start of one group of lost inputs to the next.
	 * @param SimulationRate Simulation frames per second for the session, for both Chaos and Network Prediction. 0 uses the project settings.
	 * @param NumBots Moving AI characters to spawn on the server once every player is ready, near the first player. Give them time to settle with WarmupSeconds.
	 * @param bUpdateAnimations False stops character animation on every machine, which doesn't change what is sent. Use it for GetNetworkReport with many bots.
	 * @param TimeDilation Speed of the game while the script runs. With many bots, a low value such as 0.2 keeps the simulation to one step per frame,
	 *   so that GetNetworkReport matches a game at full speed. Script times are in game time, so the test takes longer.
	 * @param bLimitBandwidth False lets the server send more than each connection's limit. Use it for GetNetworkReport, as the limit
	 *   applies to each rendered frame, so a slow editor sends less than a real server would.
	 * @return The session status.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Gunsmith|Tests")
	static FGunsmithTestSessionStatus StartTestSession(const FString& Map = TEXT(""), const FString& NetMode = TEXT("ListenServer"), int32 NumPlayers = 2, const FString& EmulationProfile = TEXT(""), int32 MinLatencyMs = 0, int32 MaxLatencyMs = 0, int32 PacketLossPercent = 0, int32 DeterminismLogLevel = 1, float WarmupSeconds = 2.0f, const FString& GameMode = TEXT(""), int32 LostInputFrames = 0, int32 LostInputPeriod = 60, int32 SimulationRate = 0, int32 NumBots = 0, bool bUpdateAnimations = true, float TimeDilation = 1.0f, bool bLimitBandwidth = true);
	
	/**
	 * Plays input on the session's players by injecting Enhanced Input actions into their local player, the same path as
	 * real input. Replaces any script already playing. If called before the session is Running, the script starts once it is.
	 * @param Steps Each input to inject or console command to run, at a time in seconds from the start of the script.
	 *   Don't overlap steps for the same action on the same instance.
	 * @param StopAfterSeconds Script time at which the session stops itself, 0 to keep it running. It first waits for up to 10 seconds for active projectiles to be destroyed.
	 * @return The session status.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Gunsmith|Tests")
	static FGunsmithTestSessionStatus RunInputScript(const TArray<FGunsmithTestInputStep>& Steps, float StopAfterSeconds = 0.0f);
	
	/**
	 * Reads the test session: its phase, script progress, worlds with their PIE instance and simulation frame, and the
	 * warnings and errors logged so far.
	 * @return The session status.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Gunsmith|Tests")
	static FGunsmithTestSessionStatus GetTestSessionStatus();
	
	/**
	 * Stops the Play In Editor session. The phase is Stopping until PIE has shut down, then Finished.
	 * @return The session status.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Gunsmith|Tests")
	static FGunsmithTestSessionStatus StopTestSession();
	
	/**
	 * Compares the determinism log captured during the last session, while it runs or after it finished. Lines are matched
	 * by stage, frame and identity fields such as ID, Owner and Target, then every other field must match exactly. Only
	 * frames both the server and a client logged are compared. Also writes each world's log to LogDirectory.
	 * @param MaxDivergences Most divergences to list, earliest first, mismatches before corrected predictions.
	 * @param SkipStages Optional comma separated stages to leave out of the comparison as well as the role specific ones.
	 * @param IgnoreFields Optional comma separated fields to leave out of the comparison as well as the local timeline ones.
	 * @return Per client counts, stage counts, correction counts and the first divergences.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Gunsmith|Tests")
	static FGunsmithDeterminismReport GetDeterminismReport(int32 MaxDivergences = 20, const FString& SkipStages = TEXT(""), const FString& IgnoreFields = TEXT(""));
	
	/**
	 * Compares the anim blueprint of every character that is animated from the simulation between the server and each client.
	 * The session has to use DeterminismLogLevel 3. A variable that differs before anything else does is usually read from
	 * live state instead of the frame being animated.
	 * @param MaxDifferences Most differences to list, by the first frame they differ on.
	 * @param Filter Optional text that the name must contain, e.g. Node, Montage or a variable name.
	 * @param FirstFrame Simulation frame to compare from, to skip differences left over from when players joined.
	 * @return Each variable, montage and anim node that differed, with its values on the first frame that it did.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Gunsmith|Tests")
	static TArray<FGunsmithAnimationDifference> GetAnimationReport(int32 MaxDifferences = 50, const FString& Filter = TEXT(""), int32 FirstFrame = 0);
	
	/**
	 * Measures how smoothly each client drew every player while the script ran. A jump is how far a frame was from even movement
	 * between the frames on either side of it. Compare a client's own player with the others in the same run, as fast
	 * animations and low frame rates also cause jumps. Also writes every frame to Motion.csv in LogDirectory.
	 * @param MaxPositionJump Centimeters a frame can be out by before it counts as a jump.
	 * @param MaxRotationJump Degrees a frame can be out by before it counts as a jump.
	 * @return Each part of each player on each client, with the client's own player first.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Gunsmith|Tests")
	static TArray<FGunsmithMotionSummary> GetMotionReport(float MaxPositionJump = 2.0f, float MaxRotationJump = 1.0f);
	
	/**
	 * Measures how much the server sent to each client while the script ran. If SimulationFramesPerFrame is more than
	 * about 1, lower TimeDilation, as the result is too low. Start the session with bLimitBandwidth off and compare the result with the limit.
	 * @return The frame rate, characters and what was sent to each client.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Gunsmith|Tests")
	static FGunsmithNetworkReport GetNetworkReport();

private:
	static void RaiseError(const FString& Message);
	static TSubclassOf<AGameModeBase> LoadGameMode(const FString& Path);
};

#endif
