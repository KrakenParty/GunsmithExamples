// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "GunsmithNetTraceCommandlet.generated.h"

/*
 *	Logs which properties use the most bandwidth in a network trace. Record one with -NetTrace=1 -trace=net -tracefile=File on the server, then run
 *	the editor with -run=GunsmithNetTrace -File=File
 */
UCLASS()
class UGunsmithNetTraceCommandlet : public UCommandlet
{
	GENERATED_BODY()
	
public:
	virtual int32 Main(const FString& Params) override;
};
