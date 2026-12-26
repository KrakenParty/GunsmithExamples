// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "Misc/EngineVersionComparison.h"

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)

#include "CoreMinimal.h"
#include "GunsmithTestTypes.generated.h"

USTRUCT(BlueprintType)
struct FGunsmithTestInputStep
{
	GENERATED_BODY()
	
	// Seconds after the script starts, in server game time
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float Time = 0.0f;
	
	// Seconds the input is held. 0 presses it for a single frame
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float Duration = 0.0f;
	
	// PIE instance whose local player receives the input, as listed in the session status worlds
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Instance = 0;
	
	// Input action to inject: its asset name (IA_Fire), the name without the IA_ prefix (Fire) or the pawn property holding it (FireAction). Leave empty to only run Command
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Action;
	
	// Raw value for axis actions, e.g. Move uses X and Y and Look is yaw and pitch added every frame. Buttons are pressed by any non zero X
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FVector Value = FVector(1.0f, 0.0f, 0.0f);
	
	// Console command run in this instance's world when the step starts, e.g. Gunsmith.Debug.MoveCharacter 1
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Command;
};

USTRUCT(BlueprintType)
struct FGunsmithTestWorldInfo
{
	GENERATED_BODY()
	
	// Pass this as an input step's Instance
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Instance = INDEX_NONE;
	
	// The name determinism log lines use for this world: Server or ClientN
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Net;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString NetMode;
	
	// The Gunsmith simulation frame the world is on
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 ServerFrame = INDEX_NONE;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float GameTime = 0.0f;
	
	// The pawn of the world's local player, empty for a dedicated server
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString LocalPawn;
	
	// Player controllers in the world: every player on the server, the local player on clients
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 NumPlayers = 0;
};

USTRUCT(BlueprintType)
struct FGunsmithTestSessionStatus
{
	GENERATED_BODY()
	
	// Idle, Starting, WaitingForPlayers, Running, Stopping or Finished
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Phase;
	
	// Start failures, steps that couldn't run and other session events
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	TArray<FString> Messages;
	
	// Seconds of server game time since the input script started
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float ScriptTime = 0.0f;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 StepsStarted = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 StepsTotal = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	bool bScriptFinished = false;
	
	// Script time at which the session stops itself, 0 if it keeps running
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float StopAfterSeconds = 0.0f;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 DeterminismLines = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Warnings = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Errors = 0;
	
	// The first distinct warnings and errors logged during the session
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	TArray<FString> Problems;
	
	// Folder GetDeterminismReport writes each world's determinism log to
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString LogDirectory;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	TArray<FGunsmithTestWorldInfo> Worlds;
};

USTRUCT(BlueprintType)
struct FGunsmithNetworkClientSummary
{
	GENERATED_BODY()
	
	// Per second of game time, so TimeDilation doesn't change it
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float KilobytesPerSecond = 0.0f;
	
	// Per second of game time
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float PacketsPerSecond = 0.0f;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 PacketsLost = 0;
	
	// The most that can be sent to the connection. With Iris, updates wait when a game needs more
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float LimitKilobytesPerSecond = 0.0f;
};

USTRUCT(BlueprintType)
struct FGunsmithNetworkReport
{
	GENERATED_BODY()
	
	// Game time that was measured
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float Seconds = 0.0f;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float FramesPerSecond = 0.0f;
	
	// More than about 1 means that updates were sent together, which uses less bandwidth than a game at full speed would. Lower TimeDilation to avoid it
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float SimulationFramesPerFrame = 0.0f;
	
	// Players and bots on the server when the session ended
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Characters = 0;
	
	// The most characters that were moving at once
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 MovingCharacters = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	bool bIris = false;
	
	// What the server sent to each client, in the order they joined
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	TArray<FGunsmithNetworkClientSummary> Clients;
};

USTRUCT(BlueprintType)
struct FGunsmithDeterminismFieldDiff
{
	GENERATED_BODY()
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Field;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Server;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Client;
};

USTRUCT(BlueprintType)
struct FGunsmithDeterminismDivergence
{
	GENERATED_BODY()
	
	// Mismatch: the client's final value differs from the server. FrameShift: the same event happened on another frame
	// MissingOnClient and ExtraOnClient: the event only happened on one side. Corrected: the client's first prediction differed and a resim fixed it
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Kind;
	
	// True when the event involves the client's own predicted pawn and so must match
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	bool bLocal = false;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Net;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Stage;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Frame = INDEX_NONE;
	
	// The identity fields the server and client lines were matched by
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Key;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	TArray<FGunsmithDeterminismFieldDiff> Fields;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString ServerLine;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString ClientLine;
};

// An anim blueprint variable, montage or anim node that differed between the server and a client on the same simulation frame
USTRUCT(BlueprintType)
struct FGunsmithAnimationDifference
{
	GENERATED_BODY()
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Net;
	
	// The character being animated
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Owner;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Name;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 FramesCompared = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 FramesDifferent = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 FirstFrame = INDEX_NONE;
	
	// The values on FirstFrame. Empty if that side didn't have this variable, montage or node
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Server;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Client;
};

// How smoothly part of a player was drawn on one client. A jump is how far a frame was from even movement between the frames on either side of it
USTRUCT(BlueprintType)
struct FGunsmithMotionSummary
{
	GENERATED_BODY()
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Net;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Actor;
	
	// True if this is the client's own player, which it predicts
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	bool bLocal = false;
	
	// Body, Mesh, Rotation or a Pose bone relative to the mesh. The client's own player also has View, ViewRotation and OnScreen, which is its head relative to the camera
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Part;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Frames = 0;
	
	// Frames that jumped by more than the limit
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Jumps = 0;
	
	// Jump sizes in centimeters, or degrees for rotations
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float Median = 0.0f;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float Percentile95 = 0.0f;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float Largest = 0.0f;
	
	// Game time of the largest jump, to find it in Motion.csv
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	float LargestTime = 0.0f;
};

USTRUCT(BlueprintType)
struct FGunsmithDeterminismClientSummary
{
	GENERATED_BODY()
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Net;
	
	// The frames both the server and this client logged, which are the only ones compared
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 FirstFrame = INDEX_NONE;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 LastFrame = INDEX_NONE;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Compared = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Matched = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Mismatched = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 FrameShifted = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Corrected = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 MissingOnClient = 0;
	
	// Hit effects that only the server applies, such as this client's rocket explosions. These aren't divergences
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 ServerOnly = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 ExtraOnClient = 0;
	
	// Divergences of events involving the client's own pawn, which fail the test
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 LocalDivergences = 0;
	
	// Divergences of other actors, which the client only sees through replication
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 RemoteDivergences = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 FirstLocalDivergenceFrame = INDEX_NONE;
};

USTRUCT(BlueprintType)
struct FGunsmithDeterminismStageCount
{
	GENERATED_BODY()
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Stage;
	
	// Lines per world, e.g. Server=12 Client1=12
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Counts;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	bool bCompared = false;
};

USTRUCT(BlueprintType)
struct FGunsmithDeterminismReport
{
	GENERATED_BODY()
	
	// True if every client had events compared and none involving its pawn diverged
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	bool bPassed = false;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString Summary;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	int32 Lines = 0;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	TArray<FGunsmithDeterminismClientSummary> Clients;
	
	// Stages that only happen when a prediction was wrong or late, such as corrections, resim requests and server overrides
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	TArray<FGunsmithDeterminismStageCount> Corrections;
	
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	TArray<FGunsmithDeterminismStageCount> Stages;
	
	// The earliest divergences across all clients. Local ones come first, then remote ones, then corrected predictions, each in frame order
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	TArray<FGunsmithDeterminismDivergence> Divergences;
	
	// Each world's log with actor names made comparable, one file per world
	UPROPERTY(BlueprintReadWrite, Category = "Gunsmith")
	FString LogDirectory;
};

#endif
