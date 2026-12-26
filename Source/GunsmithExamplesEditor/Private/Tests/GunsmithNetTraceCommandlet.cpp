// Copyright Kraken Party Limited. All Rights Reserved.

#include "Tests/GunsmithNetTraceCommandlet.h"

#include "Modules/ModuleManager.h"
#include "TraceServices/AnalysisService.h"
#include "TraceServices/ITraceServicesModule.h"
#include "TraceServices/Model/AnalysisSession.h"
#include "TraceServices/Model/NetProfiler.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GunsmithNetTraceCommandlet)

int32 UGunsmithNetTraceCommandlet::Main(const FString& Params)
{
	using namespace TraceServices;
	
	FString File;
	if (!FParse::Value(*Params, TEXT("File="), File))
	{
		return 1;
	}
	
	const TSharedPtr<const IAnalysisSession> Session = FModuleManager::LoadModuleChecked<ITraceServicesModule>("TraceServices").GetAnalysisService()->Analyze(*File);
	if (!Session)
	{
		return 1;
	}
	
	FAnalysisSessionReadScope ReadScope(*Session);
	const INetProfilerProvider* Provider = ReadNetProfilerProvider(*Session);
	if (!Provider)
	{
		return 1;
	}
	
	TArray<FNetProfilerEventType> EventTypes;
	Provider->ReadEventTypes([&EventTypes](const FNetProfilerEventType* Types, uint64 Num) { EventTypes.Append(Types, Num); });
	
	TArray<uint32> Connections;
	Provider->ReadGameInstances([Provider, &Connections](const FNetProfilerGameInstance& Instance)
	{
		Provider->ReadConnections(Instance.GameInstanceIndex, [&Connections](const FNetProfilerConnection& Connection) { Connections.Add(Connection.ConnectionIndex); });
	});
	
	for (const uint32 Connection : Connections)
	{
		const uint32 NumPackets = Provider->GetPacketCount(Connection, ENetProfilerConnectionMode::Outgoing);
		if (NumPackets == 0)
		{
			continue;
		}
		
		// The first half is mostly characters being created
		const uint32 FirstPacket = NumPackets / 2;
		double StartTime = 0.0;
		double EndTime = 0.0;
		uint64 TotalBytes = 0;
		Provider->EnumeratePackets(Connection, ENetProfilerConnectionMode::Outgoing, FirstPacket, NumPackets - 1, [&](const FNetProfilerPacket& Packet)
		{
			StartTime = TotalBytes == 0 ? Packet.TimeStamp : StartTime;
			EndTime = Packet.TimeStamp;
			TotalBytes += Packet.TotalPacketSizeInBytes;
		});
		
		const double Seconds = FMath::Max(EndTime - StartTime, UE_SMALL_NUMBER);
		UE_LOG(LogTemp, Display, TEXT("NetTrace|Connection %u|%u packets|%.1f KB/s"), Connection, NumPackets - FirstPacket, TotalBytes / Seconds / 1000.0);
		
		const TUniquePtr<ITable<FNetProfilerAggregatedStats>> Table(Provider->CreateAggregation(Connection, ENetProfilerConnectionMode::Outgoing, FirstPacket, NumPackets - 1, 0, MAX_uint32));
		TArray<FNetProfilerAggregatedStats> Stats;
		const TUniquePtr<ITableReader<FNetProfilerAggregatedStats>> Reader(Table->CreateReader());
		for (; Reader->IsValid(); Reader->NextRow())
		{
			Stats.Add(*Reader->GetCurrentRow());
		}
		
		Stats.Sort([](const FNetProfilerAggregatedStats& A, const FNetProfilerAggregatedStats& B) { return A.TotalInclusive > B.TotalInclusive; });
		for (const FNetProfilerAggregatedStats& Stat : Stats)
		{
			const FNetProfilerEventType& Type = EventTypes[Stat.EventTypeIndex];
			UE_LOG(LogTemp, Display, TEXT("NetTrace|%u|%s|%.0f/s|%.2f KB/s|%.2f KB/s exclusive"), Type.Level, Type.Name, Stat.InstanceCount / Seconds,
				Stat.TotalInclusive / 8.0 / Seconds / 1000.0, Stat.TotalExclusive / 8.0 / Seconds / 1000.0);
		}
	}
	
	return 0;
}
