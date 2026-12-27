// Copyright Kraken Party Limited. All Rights Reserved.

#include "GunsmithDeterminismAnalyzer.h"

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)

#include "HAL/FileManager.h"
#include "Internationalization/Regex.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

FGunsmithDeterminismOptions FGunsmithDeterminismAnalyzer::MakeOptions(int32 MaxDivergences, const FString& ExtraSkippedStages, const FString& ExtraIgnoredFields)
{
	FGunsmithDeterminismOptions Options;
	Options.MaxDivergences = FMath::Max(MaxDivergences, 0);
	
	// Stages that only one side logs, or that describe how a side caught up rather than what it simulated
	AddList(Options.SkippedStages, TEXT("CueQueue,CueDispatch,CueDispatchSim,CueResimSkip,Restore,RestoreSkip,")
		TEXT("RollbackFrame,RollbackQueue,PoseNotReady,RollbackStart,HitboxDrawn,HitboxRewind,ResimStart,ResimRequest,ResimBubble,ResimBounds,MassRestore,")
		TEXT("RepBodyState,RepBodyContacts,RepBody,RestSnap,ServerRest,ImpulseDrop,ImpulseReplay,ImpulseQueue,Correction,CorrectionSent,CorrectionOk,")
		TEXT("CorrectionLost,CorrectionLate,CorrectionResim,LateCue,LateCueResim,LateCueMoved,LateCueNoResim,BodyRestore,ProjForwardSim,ProjStepBehind,ProjTimeline,")
		TEXT("DamageRestore,DamageSkip,DamageQueue,ReconcileInput,Reconcile,AlteredInput,ShotUnconfirmed,ShotAdded,ShotMoved,ShotCancelled,BackendOrder,CharLaunchQueue,InterpClock,PredictedMove,PredictedMoveStart,AnimInputs,AnimPose,AnimState"));
	AddList(Options.SkippedStages, ExtraSkippedStages);
	
	// Fields that describe the local timeline or role rather than the result. Stage.Field ignores a field in one stage
	// On the server, ProjLaunch.Start is the frame the client saw. On the client, it's the predicted frame, so Offset is compared instead
	AddList(Options.IgnoredFields, TEXT("Local,Predicted,LocalControl,ForwardSim,Resim,Simulating,InSim,LastSimulated,Late,Current,Auth,Used,")
		TEXT("LastExecuted,Recent,Reapplied,Queued,QueuedFrame,Solver,DisableSolver,LatestSolver,LatestReceived,Particle,Context,ProjLaunch.Start"));
	AddList(Options.IgnoredFields, ExtraIgnoredFields);
	
	AddList(Options.HitEffectFields, TEXT("Applies,Impulses"));
	AddList(Options.HitEffectStages, TEXT("RadialOverlap,RadialVictim,Impulse"));
	AddList(Options.IdentityFields, TEXT("ID,Child,Segment,Emitter,Owner,Target,Comp,Actor,Event,Tag,Animation,Format"));
	AddList(Options.ActorFields, TEXT("Owner,Causer,Target,Actor,HitActor"));
	
	AddList(Options.CorrectionStages, TEXT("Correction,CorrectionLost,CorrectionLate,CorrectionResim,LateCue,LateCueResim,LateCueMoved,LateCueNoResim,")
		TEXT("Reconcile,ReconcileInput,ResimRequest,DamageRestore,DamageSkip,ImpulseDrop,RestSnap,ServerRest,BodyRestore,CueResimSkip"));
	
	return Options;
}

void FGunsmithDeterminismAnalyzer::ParseLines(const TArray<FString>& Lines, const TMap<FString, TMap<FString, FString>>& ActorNames, TArray<FGunsmithDeterminismEntry>& OutEntries)
{
	OutEntries.Reserve(OutEntries.Num() + Lines.Num());
	
	for (const FString& Line : Lines)
	{
		FGunsmithDeterminismEntry Entry;
		if (!ParseLine(Line, Entry))
		{
			continue;
		}
		
		Entry.Text = ReplaceActorNames(Entry.Text, ActorNames.Find(Entry.Net));
		// CompareAnimation parses these, as their values can contain anything
		if (Entry.Stage != TEXT("AnimState"))
		{
			ParseFields(Entry.Text, Entry.Fields);
		}
		
		OutEntries.Add(MoveTemp(Entry));
	}
}

TArray<FGunsmithAnimationDifference> FGunsmithDeterminismAnalyzer::CompareAnimation(const TArray<FGunsmithDeterminismEntry>& Entries, int32 MaxDifferences, const FString& Filter, int32 FirstFrame)
{
	TMap<FString, TMap<FString, FString>> ServerStates;
	auto MakeStateKey = [](const FString& Owner, int32 Frame) { return FString::Printf(TEXT("%s %d"), *Owner, Frame); };
	
	for (const FGunsmithDeterminismEntry& Entry : Entries)
	{
		if (Entry.Stage == TEXT("AnimState") && Entry.Net == TEXT("Server") && Entry.Frame >= FirstFrame)
		{
			FString Owner;
			TMap<FString, FString> Values;
			ParseAnimState(Entry, Filter, Owner, Values);
			ServerStates.Add(MakeStateKey(Owner, Entry.Frame), MoveTemp(Values));
		}
	}
	
	TMap<FString, FGunsmithAnimationDifference> Differences;
	for (const FGunsmithDeterminismEntry& Entry : Entries)
	{
		if (Entry.Stage != TEXT("AnimState") || Entry.Net == TEXT("Server"))
		{
			continue;
		}
		
		FString Owner;
		TMap<FString, FString> ClientValues;
		ParseAnimState(Entry, Filter, Owner, ClientValues);
		
		const TMap<FString, FString>* ServerValues = ServerStates.Find(MakeStateKey(Owner, Entry.Frame));
		if (!ServerValues)
		{
			continue;
		}
		
		TSet<FString> Names;
		ServerValues->GetKeys(Names);
		for (const TPair<FString, FString>& ClientValue : ClientValues)
		{
			Names.Add(ClientValue.Key);
		}
		
		for (const FString& Name : Names)
		{
			FGunsmithAnimationDifference& Difference = Differences.FindOrAdd(Entry.Net + Owner + Name);
			Difference.FramesCompared++;
			
			const FString ServerValue = ServerValues->FindRef(Name);
			const FString ClientValue = ClientValues.FindRef(Name);
			if (ServerValue.Equals(ClientValue, ESearchCase::CaseSensitive))
			{
				continue;
			}
			
			Difference.FramesDifferent++;
			if (Difference.FirstFrame == INDEX_NONE || Entry.Frame < Difference.FirstFrame)
			{
				Difference.Net = Entry.Net;
				Difference.Owner = Owner;
				Difference.Name = Name;
				Difference.FirstFrame = Entry.Frame;
				Difference.Server = ServerValue;
				Difference.Client = ClientValue;
			}
		}
	}
	
	TArray<FGunsmithAnimationDifference> Result;
	for (TPair<FString, FGunsmithAnimationDifference>& Difference : Differences)
	{
		if (Difference.Value.FramesDifferent > 0)
		{
			Result.Add(MoveTemp(Difference.Value));
		}
	}
	
	Result.StableSort([](const FGunsmithAnimationDifference& Lhs, const FGunsmithAnimationDifference& Rhs)
	{
		return Lhs.FirstFrame != Rhs.FirstFrame ? Lhs.FirstFrame < Rhs.FirstFrame : Lhs.FramesDifferent > Rhs.FramesDifferent;
	});
	
	Result.SetNum(FMath::Clamp(MaxDifferences, 0, Result.Num()));
	return Result;
}

FGunsmithDeterminismReport FGunsmithDeterminismAnalyzer::Compare(const TArray<FGunsmithDeterminismEntry>& Entries, const FGunsmithDeterminismOptions& Options)
{
	typedef TArray<const FGunsmithDeterminismEntry*> FEntryList;
	const FString ServerNet = TEXT("Server");
	
	FGunsmithDeterminismReport Report;
	Report.Lines = Entries.Num();
	
	TArray<FString> Nets;
	TMap<FString, TMap<FString, int32>> StageCounts;
	for (const FGunsmithDeterminismEntry& Entry : Entries)
	{
		Nets.AddUnique(Entry.Net);
		StageCounts.FindOrAdd(Entry.Stage).FindOrAdd(Entry.Net)++;
	}
	
	Nets.Sort([&ServerNet](const FString& Lhs, const FString& Rhs)
	{
		if ((Lhs == ServerNet) != (Rhs == ServerNet))
		{
			return Lhs == ServerNet;
		}
		
		return Lhs.Len() != Rhs.Len() ? Lhs.Len() < Rhs.Len() : Lhs < Rhs;
	});
	
	TArray<FString> Stages;
	StageCounts.GenerateKeyArray(Stages);
	Stages.Sort();
	
	for (const FString& Stage : Stages)
	{
		FGunsmithDeterminismStageCount Count;
		Count.Stage = Stage;
		Count.bCompared = !Options.SkippedStages.Contains(Stage);
		
		for (const FString& Net : Nets)
		{
			if (const int32* NumLines = StageCounts[Stage].Find(Net))
			{
				Count.Counts += FString::Printf(TEXT("%s%s=%d"), Count.Counts.IsEmpty() ? TEXT("") : TEXT(" "), *Net, *NumLines);
			}
		}
		
		(Options.CorrectionStages.Contains(Stage) ? Report.Corrections : Report.Stages).Add(Count);
	}
	
	TArray<FGunsmithDeterminismDivergence> Divergences;
	TArray<FGunsmithDeterminismDivergence> Corrections;
	
	for (const FString& Net : Nets)
	{
		if (!Net.StartsWith(TEXT("Client")))
		{
			continue;
		}
		
		FGunsmithDeterminismClientSummary& Summary = Report.Clients.AddDefaulted_GetRef();
		Summary.Net = Net;
		
		int32 ServerFirst = MAX_int32;
		int32 ServerLast = MIN_int32;
		int32 ClientFirst = MAX_int32;
		int32 ClientLast = MIN_int32;
		for (const FGunsmithDeterminismEntry& Entry : Entries)
		{
			if (Entry.Frame < 0)
			{
				continue;
			}
			
			if (Entry.Net == ServerNet)
			{
				ServerFirst = FMath::Min(ServerFirst, Entry.Frame);
				ServerLast = FMath::Max(ServerLast, Entry.Frame);
			}
			else if (Entry.Net == Net)
			{
				ClientFirst = FMath::Min(ClientFirst, Entry.Frame);
				ClientLast = FMath::Max(ClientLast, Entry.Frame);
			}
		}
		
		Summary.FirstFrame = FMath::Max(ServerFirst, ClientFirst);
		Summary.LastFrame = FMath::Min(ServerLast, ClientLast);
		if (Summary.FirstFrame > Summary.LastFrame)
		{
			Summary.FirstFrame = INDEX_NONE;
			Summary.LastFrame = INDEX_NONE;
			continue;
		}
		
		TMap<FString, FEntryList> ServerGroups;
		TMap<FString, FEntryList> ClientGroups;
		const TMap<FString, int32> FirstFramesBehind = FindFirstFramesBehind(Entries, Net);
		for (const FGunsmithDeterminismEntry& Entry : Entries)
		{
			if ((Entry.Net != ServerNet && Entry.Net != Net) || Entry.Frame < Summary.FirstFrame || Entry.Frame > Summary.LastFrame || Options.SkippedStages.Contains(Entry.Stage) || IsStepBehind(Entry, FirstFramesBehind))
			{
				continue;
			}
			
			TMap<FString, FEntryList>& Groups = Entry.Net == ServerNet ? ServerGroups : ClientGroups;
			Groups.FindOrAdd(MakeKey(Entry, Options.IdentityFields, true)).Add(&Entry);
		}
		
		TSet<FString> Keys;
		for (const TPair<FString, FEntryList>& Group : ServerGroups)
		{
			Keys.Add(Group.Key);
		}
		
		for (const TPair<FString, FEntryList>& Group : ClientGroups)
		{
			Keys.Add(Group.Key);
		}
		
		auto AddDivergence = [&Options, &Net, &Summary, &Divergences](const TCHAR* Kind, const FGunsmithDeterminismEntry* Server, const FGunsmithDeterminismEntry* Client, TArray<FGunsmithDeterminismFieldDiff>&& Fields)
		{
			FGunsmithDeterminismDivergence& Divergence = Divergences.Add_GetRef(MakeDivergence(Kind, Net, MakeKey(Server ? *Server : *Client, Options.IdentityFields, false), Server, Client));
			Divergence.Fields = MoveTemp(Fields);
			Divergence.bLocal = (Server && IsLocal(*Server, Options, Net)) || (Client && IsLocal(*Client, Options, Net));
			(Divergence.bLocal ? Summary.LocalDivergences : Summary.RemoteDivergences)++;
			if (Divergence.bLocal)
			{
				Summary.FirstLocalDivergenceFrame = Summary.FirstLocalDivergenceFrame == INDEX_NONE ? Divergence.Frame : FMath::Min(Summary.FirstLocalDivergenceFrame, Divergence.Frame);
			}
		};
		
		FEntryList UnmatchedServer;
		TMap<FString, FEntryList> UnmatchedClient;
		
		for (const FString& Key : Keys)
		{
			const FEntryList* ServerGroup = ServerGroups.Find(Key);
			const FEntryList* ClientGroup = ClientGroups.Find(Key);
			const int32 NumServer = ServerGroup ? ServerGroup->Num() : 0;
			const int32 NumClient = ClientGroup ? ClientGroup->Num() : 0;
			
			// A resim logs the client's frames again, so a frame's last lines are the final result and its first lines are the original prediction
			if (NumServer == 0)
			{
				UnmatchedClient.FindOrAdd(MakeKey(*ClientGroup->Last(), Options.IdentityFields, false)).Add(ClientGroup->Last());
				continue;
			}
			
			const int32 FinalOffset = FMath::Max(NumClient - NumServer, 0);
			const int32 NumCompared = FMath::Min(NumServer, NumClient);
			for (int32 Index = 0; Index < NumCompared; Index++)
			{
				const FGunsmithDeterminismEntry& ServerEntry = *(*ServerGroup)[Index];
				const FGunsmithDeterminismEntry& FinalEntry = *(*ClientGroup)[FinalOffset + Index];
				Summary.Compared++;
				
				TArray<FGunsmithDeterminismFieldDiff> Diffs;
				CompareFields(ServerEntry, FinalEntry, Options, Diffs);
				if (Diffs.Num() > 0)
				{
					Summary.Mismatched++;
					AddDivergence(TEXT("Mismatch"), &ServerEntry, &FinalEntry, MoveTemp(Diffs));
					continue;
				}
				
				Summary.Matched++;
				if (FinalOffset > 0)
				{
					const FGunsmithDeterminismEntry& FirstEntry = *(*ClientGroup)[Index];
					TArray<FGunsmithDeterminismFieldDiff> FirstDiffs;
					CompareFields(ServerEntry, FirstEntry, Options, FirstDiffs);
					if (FirstDiffs.Num() > 0)
					{
						Summary.Corrected++;
						
						FGunsmithDeterminismDivergence& Correction = Corrections.Add_GetRef(MakeDivergence(TEXT("Corrected"), Net, Key, &ServerEntry, &FirstEntry));
						Correction.Fields = MoveTemp(FirstDiffs);
						Correction.bLocal = IsLocal(ServerEntry, Options, Net);
					}
				}
			}
			
			for (int32 Index = NumCompared; Index < NumServer; Index++)
			{
				UnmatchedServer.Add((*ServerGroup)[Index]);
			}
		}
		
		// Events left over on both sides with the same identity happened on different frames
		UnmatchedServer.StableSort([](const FGunsmithDeterminismEntry& Lhs, const FGunsmithDeterminismEntry& Rhs)
		{
			return Lhs.Frame < Rhs.Frame;
		});
		
		for (TPair<FString, FEntryList>& Group : UnmatchedClient)
		{
			Group.Value.StableSort([](const FGunsmithDeterminismEntry& Lhs, const FGunsmithDeterminismEntry& Rhs)
			{
				return Lhs.Frame < Rhs.Frame;
			});
		}
		
		const TSet<const FGunsmithDeterminismEntry*> ServerOnlyHitEffects = FindServerOnlyHitEffects(Entries, Options, ServerNet, Net);
		for (const FGunsmithDeterminismEntry* ServerEntry : UnmatchedServer)
		{
			if (ServerOnlyHitEffects.Contains(ServerEntry))
			{
				Summary.ServerOnly++;
				continue;
			}
			
			FEntryList* ClientGroup = UnmatchedClient.Find(MakeKey(*ServerEntry, Options.IdentityFields, false));
			if (!ClientGroup || ClientGroup->IsEmpty())
			{
				Summary.MissingOnClient++;
				AddDivergence(TEXT("MissingOnClient"), ServerEntry, nullptr, TArray<FGunsmithDeterminismFieldDiff>());
				continue;
			}
			
			const FGunsmithDeterminismEntry* ClientEntry = (*ClientGroup)[0];
			ClientGroup->RemoveAt(0);
			Summary.FrameShifted++;
			
			TArray<FGunsmithDeterminismFieldDiff> Diffs;
			FGunsmithDeterminismFieldDiff& FrameDiff = Diffs.AddDefaulted_GetRef();
			FrameDiff.Field = TEXT("F");
			FrameDiff.Server = FString::FromInt(ServerEntry->Frame);
			FrameDiff.Client = FString::FromInt(ClientEntry->Frame);
			CompareFields(*ServerEntry, *ClientEntry, Options, Diffs);
			AddDivergence(TEXT("FrameShift"), ServerEntry, ClientEntry, MoveTemp(Diffs));
		}
		
		for (const TPair<FString, FEntryList>& Group : UnmatchedClient)
		{
			for (const FGunsmithDeterminismEntry* ClientEntry : Group.Value)
			{
				Summary.ExtraOnClient++;
				AddDivergence(TEXT("ExtraOnClient"), nullptr, ClientEntry, TArray<FGunsmithDeterminismFieldDiff>());
			}
		}
	}
	
	Divergences.StableSort([](const FGunsmithDeterminismDivergence& Lhs, const FGunsmithDeterminismDivergence& Rhs)
	{
		if (Lhs.bLocal != Rhs.bLocal)
		{
			return Lhs.bLocal;
		}
		
		return Lhs.Frame != Rhs.Frame ? Lhs.Frame < Rhs.Frame : Lhs.Net < Rhs.Net;
	});
	
	Corrections.StableSort([](const FGunsmithDeterminismDivergence& Lhs, const FGunsmithDeterminismDivergence& Rhs)
	{
		return Lhs.Frame != Rhs.Frame ? Lhs.Frame < Rhs.Frame : Lhs.Net < Rhs.Net;
	});
	
	Divergences.SetNum(FMath::Min(Divergences.Num(), Options.MaxDivergences));
	Corrections.SetNum(FMath::Min(Corrections.Num(), Options.MaxDivergences - Divergences.Num()));
	Report.Divergences = MoveTemp(Divergences);
	Report.Divergences.Append(MoveTemp(Corrections));
	
	Report.bPassed = Nets.Contains(ServerNet) && Report.Clients.Num() > 0;
	for (const FGunsmithDeterminismClientSummary& Summary : Report.Clients)
	{
		Report.bPassed &= Summary.Compared > 0 && Summary.LocalDivergences == 0;
		
		Report.Summary += FString::Printf(TEXT("%s%s: frames %d-%d, %d compared, %d local divergences"), Report.Summary.IsEmpty() ? TEXT("") : TEXT("; "), *Summary.Net, Summary.FirstFrame, Summary.LastFrame, Summary.Compared, Summary.LocalDivergences);
		if (Summary.FirstLocalDivergenceFrame != INDEX_NONE)
		{
			Report.Summary += FString::Printf(TEXT(" (first F=%d)"), Summary.FirstLocalDivergenceFrame);
		}
		
		Report.Summary += FString::Printf(TEXT(", %d remote divergences, %d corrected predictions, %d server-only hit effects"), Summary.RemoteDivergences, Summary.Corrected, Summary.ServerOnly);
	}
	
	if (!Nets.Contains(ServerNet) || Report.Clients.IsEmpty())
	{
		Report.Summary = FString::Printf(TEXT("Nothing to compare: the log needs Server and Client lines, it has %s"), Nets.IsEmpty() ? TEXT("none") : *FString::Join(Nets, TEXT(", ")));
	}
	
	return Report;
}

void FGunsmithDeterminismAnalyzer::WriteLogs(const TArray<FGunsmithDeterminismEntry>& Entries, const FString& Directory)
{
	TMap<FString, TArray<const FGunsmithDeterminismEntry*>> EntriesByNet;
	for (const FGunsmithDeterminismEntry& Entry : Entries)
	{
		EntriesByNet.FindOrAdd(Entry.Net).Add(&Entry);
	}
	
	IFileManager::Get().MakeDirectory(*Directory, true);
	
	for (TPair<FString, TArray<const FGunsmithDeterminismEntry*>>& NetEntries : EntriesByNet)
	{
		NetEntries.Value.StableSort([](const FGunsmithDeterminismEntry& Lhs, const FGunsmithDeterminismEntry& Rhs)
		{
			return Lhs.Frame < Rhs.Frame;
		});
		
		TArray<FString> Lines;
		Lines.Reserve(NetEntries.Value.Num());
		for (const FGunsmithDeterminismEntry* Entry : NetEntries.Value)
		{
			Lines.Add(MakeLine(*Entry));
		}
		
		FFileHelper::SaveStringArrayToFile(Lines, *FPaths::Combine(Directory, NetEntries.Key + TEXT(".log")));
	}
}

bool FGunsmithDeterminismAnalyzer::ParseLine(const FString& Line, FGunsmithDeterminismEntry& OutEntry)
{
	int32 NetEnd = INDEX_NONE;
	if (!Line.StartsWith(TEXT("[")) || !Line.FindChar(TEXT(']'), NetEnd))
	{
		return false;
	}
	
	OutEntry.Net = Line.Mid(1, NetEnd - 1);
	
	const int32 Length = Line.Len();
	int32 Index = NetEnd + 1;
	while (Index < Length && FChar::IsWhitespace(Line[Index]))
	{
		Index++;
	}
	
	const int32 StageStart = Index;
	while (Index < Length && !FChar::IsWhitespace(Line[Index]))
	{
		Index++;
	}
	
	OutEntry.Stage = Line.Mid(StageStart, Index - StageStart);
	
	while (Index < Length && FChar::IsWhitespace(Line[Index]))
	{
		Index++;
	}
	
	if (Index + 2 > Length || Line[Index] != TEXT('F') || Line[Index + 1] != TEXT('='))
	{
		return false;
	}
	
	Index += 2;
	const int32 FrameStart = Index;
	while (Index < Length && (FChar::IsDigit(Line[Index]) || Line[Index] == TEXT('-')))
	{
		Index++;
	}
	
	OutEntry.Frame = FCString::Atoi(*Line.Mid(FrameStart, Index - FrameStart));
	OutEntry.Text = Line.Mid(Index).TrimStartAndEnd();
	return !OutEntry.Stage.IsEmpty();
}

void FGunsmithDeterminismAnalyzer::ParseAnimState(const FGunsmithDeterminismEntry& Entry, const FString& Filter, FString& OutOwner, TMap<FString, FString>& OutValues)
{
	// The owner comes first, then each name is followed by its value
	TArray<FString> Parts;
	Entry.Text.ParseIntoArray(Parts, TEXT("\t"), false);
	
	// Each world has its own prefix in object paths
	static const FRegexPattern WorldPrefixPattern(TEXT("UEDPIE_\\d+_"));
	
	OutOwner = Parts.IsEmpty() ? FString() : Parts[0].TrimStartAndEnd();
	
	for (int32 Index = 1; Index + 1 < Parts.Num(); Index += 2)
	{
		if (Filter.IsEmpty() || Parts[Index].Contains(Filter))
		{
			FString Value = Parts[Index + 1];
			if (Value.Contains(TEXT("UEDPIE_")))
			{
				FString StrippedValue;
				int32 CopiedTo = 0;
				FRegexMatcher Matcher(WorldPrefixPattern, Value);
				while (Matcher.FindNext())
				{
					StrippedValue += Value.Mid(CopiedTo, Matcher.GetMatchBeginning() - CopiedTo);
					CopiedTo = Matcher.GetMatchEnding();
				}
				
				Value = StrippedValue + Value.Mid(CopiedTo);
			}
			
			OutValues.Add(Parts[Index], MoveTemp(Value));
		}
	}
}

void FGunsmithDeterminismAnalyzer::ParseFields(const FString& Text, TArray<TPair<FString, FString>>& OutFields)
{
	FString Words;
	const int32 Length = Text.Len();
	int32 Index = 0;
	
	while (Index < Length)
	{
		while (Index < Length && FChar::IsWhitespace(Text[Index]))
		{
			Index++;
		}
		
		const int32 TokenStart = Index;
		while (Index < Length && IsNameCharacter(Text[Index]))
		{
			Index++;
		}
		
		if (Index > TokenStart && Index < Length && Text[Index] == TEXT('='))
		{
			FString Key = Text.Mid(TokenStart, Index - TokenStart);
			Index++;
			
			const int32 ValueStart = Index;
			int32 Depth = 0;
			while (Index < Length && (Depth > 0 || !FChar::IsWhitespace(Text[Index])))
			{
				const TCHAR Character = Text[Index];
				if (Character == TEXT('(') || Character == TEXT('{') || Character == TEXT('['))
				{
					Depth++;
				}
				else if ((Character == TEXT(')') || Character == TEXT('}') || Character == TEXT(']')) && Depth > 0)
				{
					Depth--;
				}
				
				Index++;
			}
			
			OutFields.Emplace(MoveTemp(Key), Text.Mid(ValueStart, Index - ValueStart));
			continue;
		}
		
		while (Index < Length && !FChar::IsWhitespace(Text[Index]))
		{
			Index++;
		}
		
		if (Index > TokenStart)
		{
			Words += (Words.IsEmpty() ? TEXT("") : TEXT(" ")) + Text.Mid(TokenStart, Index - TokenStart);
		}
	}
	
	if (!Words.IsEmpty())
	{
		OutFields.Emplace(TEXT("Text"), MoveTemp(Words));
	}
}

FString FGunsmithDeterminismAnalyzer::ReplaceActorNames(const FString& Text, const TMap<FString, FString>* Names)
{
	if (!Names || Names->IsEmpty())
	{
		return Text;
	}
	
	FString Result;
	Result.Reserve(Text.Len());
	
	const int32 Length = Text.Len();
	int32 Index = 0;
	while (Index < Length)
	{
		if (!IsNameCharacter(Text[Index]))
		{
			Result.AppendChar(Text[Index++]);
			continue;
		}
		
		const int32 NameStart = Index;
		while (Index < Length && IsNameCharacter(Text[Index]))
		{
			Index++;
		}
		
		const FString Name = Text.Mid(NameStart, Index - NameStart);
		const FString* SharedName = Names->Find(Name);
		Result += SharedName ? *SharedName : Name;
	}
	
	return Result;
}

FString FGunsmithDeterminismAnalyzer::MakeKey(const FGunsmithDeterminismEntry& Entry, const TSet<FString>& IdentityFields, bool bIncludeFrame)
{
	FString Key = bIncludeFrame ? FString::Printf(TEXT("%s F=%d"), *Entry.Stage, Entry.Frame) : Entry.Stage;
	// Struct values such as a hit's Target={X=...} are results to compare rather than names
	for (const TPair<FString, FString>& Field : Entry.Fields)
	{
		if (IdentityFields.Contains(Field.Key) && !Field.Value.StartsWith(TEXT("{")) && !Field.Value.StartsWith(TEXT("(")))
		{
			Key += FString::Printf(TEXT(" %s=%s"), *Field.Key, *Field.Value);
		}
	}
	
	return Key;
}

bool FGunsmithDeterminismAnalyzer::IsLocal(const FGunsmithDeterminismEntry& Entry, const FGunsmithDeterminismOptions& Options, const FString& Net)
{
	const TSet<FString>* LocalActors = Options.LocalActors.Find(Net);
	if (!LocalActors)
	{
		return false;
	}
	
	for (const TPair<FString, FString>& Field : Entry.Fields)
	{
		if (Options.ActorFields.Contains(Field.Key) && LocalActors->Contains(Field.Value))
		{
			return true;
		}
	}
	
	return false;
}

const FString* FGunsmithDeterminismAnalyzer::FindField(const FGunsmithDeterminismEntry& Entry, const FString& Key)
{
	const TPair<FString, FString>* Field = Entry.Fields.FindByPredicate([&Key](const TPair<FString, FString>& Candidate)
	{
		return Candidate.Key == Key;
	});
	
	return Field ? &Field->Value : nullptr;
}

TSet<const FGunsmithDeterminismEntry*> FGunsmithDeterminismAnalyzer::FindServerOnlyHitEffects(const TArray<FGunsmithDeterminismEntry>& Entries, const FGunsmithDeterminismOptions& Options, const FString& ServerNet, const FString& Net)
{
	TSet<const FGunsmithDeterminismEntry*> HitEffects;
	
	// A projectile logs its hit effects between its ProjDamage line and the next projectile line
	int32 HitEffectFrame = INDEX_NONE;
	for (const FGunsmithDeterminismEntry& Entry : Entries)
	{
		if (Entry.Net != ServerNet)
		{
			continue;
		}
		
		if (Entry.Stage.StartsWith(TEXT("Proj")))
		{
			const FString* ServerApplied = Entry.Stage == TEXT("ProjDamage") ? FindField(Entry, TEXT("ServerApplied")) : nullptr;
			HitEffectFrame = ServerApplied && *ServerApplied == TEXT("1") && IsLocal(Entry, Options, Net) ? Entry.Frame : INDEX_NONE;
		}
		else if (HitEffectFrame != INDEX_NONE && Entry.Frame == HitEffectFrame && Options.HitEffectStages.Contains(Entry.Stage))
		{
			HitEffects.Add(&Entry);
		}
	}
	
	return HitEffects;
}

TMap<FString, int32> FGunsmithDeterminismAnalyzer::FindFirstFramesBehind(const TArray<FGunsmithDeterminismEntry>& Entries, const FString& Net)
{
	TMap<FString, int32> FirstFramesBehind;
	for (const FGunsmithDeterminismEntry& Entry : Entries)
	{
		if (Entry.Net == Net && Entry.Stage == TEXT("ProjStepBehind"))
		{
			int32& FirstFrame = FirstFramesBehind.FindOrAdd(MakeProjectileKey(Entry), Entry.Frame);
			FirstFrame = FMath::Min(FirstFrame, Entry.Frame);
		}
	}
	
	return FirstFramesBehind;
}

bool FGunsmithDeterminismAnalyzer::IsStepBehind(const FGunsmithDeterminismEntry& Entry, const TMap<FString, int32>& FirstFramesBehind)
{
	// Where it ends and what it hits are still compared
	if (Entry.Stage != TEXT("ProjStep") && Entry.Stage != TEXT("ProjTrace"))
	{
		return false;
	}
	
	const int32* FirstFrame = FirstFramesBehind.Find(MakeProjectileKey(Entry));
	return FirstFrame && Entry.Frame >= *FirstFrame;
}

FString FGunsmithDeterminismAnalyzer::MakeProjectileKey(const FGunsmithDeterminismEntry& Entry)
{
	const FString* Owner = FindField(Entry, TEXT("Owner"));
	const FString* ID = FindField(Entry, TEXT("ID"));
	return FString::Printf(TEXT("%s|%s"), Owner ? **Owner : TEXT(""), ID ? **ID : TEXT(""));
}

bool FGunsmithDeterminismAnalyzer::IsIgnoredField(const FGunsmithDeterminismEntry& Entry, const FString& Field, const FGunsmithDeterminismOptions& Options)
{
	return Options.IgnoredFields.Contains(Field) || Options.IdentityFields.Contains(Field) || Options.IgnoredFields.Contains(Entry.Stage + TEXT(".") + Field);
}

FString FGunsmithDeterminismAnalyzer::MakeLine(const FGunsmithDeterminismEntry& Entry)
{
	return FString::Printf(TEXT("F=%d %s %s"), Entry.Frame, *Entry.Stage, *Entry.Text);
}

void FGunsmithDeterminismAnalyzer::CompareFields(const FGunsmithDeterminismEntry& Server, const FGunsmithDeterminismEntry& Client, const FGunsmithDeterminismOptions& Options, TArray<FGunsmithDeterminismFieldDiff>& OutDiffs)
{
	const FString Missing = TEXT("<missing>");
	
	const FString* ServerApplied = FindField(Client, TEXT("ServerApplied"));
	const bool bShooterWaitsForServer = ServerApplied && *ServerApplied == TEXT("1") && IsLocal(Client, Options, Client.Net);
	
	for (const TPair<FString, FString>& Field : Server.Fields)
	{
		if (IsIgnoredField(Server, Field.Key, Options))
		{
			continue;
		}
		
		const FString* ClientValue = FindField(Client, Field.Key);
		if (ClientValue && *ClientValue == TEXT("0") && bShooterWaitsForServer && Options.HitEffectFields.Contains(Field.Key))
		{
			continue;
		}
		
		if (!ClientValue || !ClientValue->Equals(Field.Value, ESearchCase::CaseSensitive))
		{
			FGunsmithDeterminismFieldDiff& Diff = OutDiffs.AddDefaulted_GetRef();
			Diff.Field = Field.Key;
			Diff.Server = Field.Value;
			Diff.Client = ClientValue ? *ClientValue : Missing;
		}
	}
	
	for (const TPair<FString, FString>& Field : Client.Fields)
	{
		if (!IsIgnoredField(Client, Field.Key, Options) && !FindField(Server, Field.Key))
		{
			FGunsmithDeterminismFieldDiff& Diff = OutDiffs.AddDefaulted_GetRef();
			Diff.Field = Field.Key;
			Diff.Server = Missing;
			Diff.Client = Field.Value;
		}
	}
}

FGunsmithDeterminismDivergence FGunsmithDeterminismAnalyzer::MakeDivergence(const TCHAR* Kind, const FString& Net, const FString& Key, const FGunsmithDeterminismEntry* Server, const FGunsmithDeterminismEntry* Client)
{
	const FGunsmithDeterminismEntry* Entry = Server ? Server : Client;
	
	FGunsmithDeterminismDivergence Divergence;
	Divergence.Kind = Kind;
	Divergence.Net = Net;
	Divergence.Stage = Entry->Stage;
	Divergence.Frame = Entry->Frame;
	Divergence.Key = Key;
	Divergence.ServerLine = Server ? MakeLine(*Server) : FString();
	Divergence.ClientLine = Client ? MakeLine(*Client) : FString();
	return Divergence;
}

void FGunsmithDeterminismAnalyzer::AddList(TSet<FString>& Set, const FString& List)
{
	TArray<FString> Items;
	List.ParseIntoArray(Items, TEXT(","));
	
	for (const FString& Item : Items)
	{
		const FString Trimmed = Item.TrimStartAndEnd();
		if (!Trimmed.IsEmpty())
		{
			Set.Add(Trimmed);
		}
	}
}

bool FGunsmithDeterminismAnalyzer::IsNameCharacter(TCHAR Character)
{
	return FChar::IsAlnum(Character) || Character == TEXT('_');
}

#endif
