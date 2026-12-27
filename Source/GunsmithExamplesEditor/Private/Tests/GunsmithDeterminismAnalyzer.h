// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "Misc/EngineVersionComparison.h"

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)

#include "CoreMinimal.h"
#include "GunsmithTestTypes.h"

struct FGunsmithDeterminismEntry
{
	FString Net;
	FString Stage;
	int32 Frame = INDEX_NONE;
	FString Text;
	TArray<TPair<FString, FString>> Fields;
};

struct FGunsmithDeterminismOptions
{
	int32 MaxDivergences = 20;
	TSet<FString> SkippedStages;
	TSet<FString> IgnoredFields;
	// Can be 0 on the shooter's client when the line has ServerApplied=1
	TSet<FString> HitEffectFields;
	// Logged by a projectile's hit effects, so missing on the shooter's client when only the server applies them
	TSet<FString> HitEffectStages;
	TSet<FString> IdentityFields;
	TSet<FString> CorrectionStages;
	TSet<FString> ActorFields;
	
	// The shared names of each client's own pawns
	TMap<FString, TSet<FString>> LocalActors;
};

// Compares the server's Gunsmith.Debug.DeterminismLog output with each client's
class FGunsmithDeterminismAnalyzer
{
public:
	static FGunsmithDeterminismOptions MakeOptions(int32 MaxDivergences, const FString& ExtraSkippedStages, const FString& ExtraIgnoredFields);
	
	// ActorNames maps each world's actor names to names shared by the server and clients
	static void ParseLines(const TArray<FString>& Lines, const TMap<FString, TMap<FString, FString>>& ActorNames, TArray<FGunsmithDeterminismEntry>& OutEntries);
	static FGunsmithDeterminismReport Compare(const TArray<FGunsmithDeterminismEntry>& Entries, const FGunsmithDeterminismOptions& Options);
	static TArray<FGunsmithAnimationDifference> CompareAnimation(const TArray<FGunsmithDeterminismEntry>& Entries, int32 MaxDifferences, const FString& Filter, int32 FirstFrame);
	static void WriteLogs(const TArray<FGunsmithDeterminismEntry>& Entries, const FString& Directory);

private:
	static bool ParseLine(const FString& Line, FGunsmithDeterminismEntry& OutEntry);
	static void ParseAnimState(const FGunsmithDeterminismEntry& Entry, const FString& Filter, FString& OutOwner, TMap<FString, FString>& OutValues);
	static void ParseFields(const FString& Text, TArray<TPair<FString, FString>>& OutFields);
	static FString ReplaceActorNames(const FString& Text, const TMap<FString, FString>* Names);
	static FString MakeKey(const FGunsmithDeterminismEntry& Entry, const TSet<FString>& IdentityFields, bool bIncludeFrame);
	static bool IsLocal(const FGunsmithDeterminismEntry& Entry, const FGunsmithDeterminismOptions& Options, const FString& Net);
	static const FString* FindField(const FGunsmithDeterminismEntry& Entry, const FString& Key);
	static TSet<const FGunsmithDeterminismEntry*> FindServerOnlyHitEffects(const TArray<FGunsmithDeterminismEntry>& Entries, const FGunsmithDeterminismOptions& Options, const FString& ServerNet, const FString& Net);
	// Returns the frame that each projectile started to fall behind the server's on
	static TMap<FString, int32> FindFirstFramesBehind(const TArray<FGunsmithDeterminismEntry>& Entries, const FString& Net);
	static bool IsStepBehind(const FGunsmithDeterminismEntry& Entry, const TMap<FString, int32>& FirstFramesBehind);
	static FString MakeProjectileKey(const FGunsmithDeterminismEntry& Entry);
	static bool IsIgnoredField(const FGunsmithDeterminismEntry& Entry, const FString& Field, const FGunsmithDeterminismOptions& Options);
	static FString MakeLine(const FGunsmithDeterminismEntry& Entry);
	static void CompareFields(const FGunsmithDeterminismEntry& Server, const FGunsmithDeterminismEntry& Client, const FGunsmithDeterminismOptions& Options, TArray<FGunsmithDeterminismFieldDiff>& OutDiffs);
	static FGunsmithDeterminismDivergence MakeDivergence(const TCHAR* Kind, const FString& Net, const FString& Key, const FGunsmithDeterminismEntry* Server, const FGunsmithDeterminismEntry* Client);
	static void AddList(TSet<FString>& Set, const FString& List);
	static bool IsNameCharacter(TCHAR Character);
};

#endif
