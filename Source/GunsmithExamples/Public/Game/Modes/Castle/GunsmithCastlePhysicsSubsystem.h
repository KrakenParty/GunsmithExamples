// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GunsmithCastlePhysicsSubsystem.generated.h"

/**
 *	Changes physics settings while a castle level is open. Unreal saves some of them on each stone when it's added to physics, so they have to be set before then on both the server and clients
 */
UCLASS()
class GUNSMITHEXAMPLES_API UGunsmithCastlePhysicsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// UWorldSubsystem Begin
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	// UWorldSubsystem End

private:
	static void SetUsesCastleSettings(bool bUsesCastleSettings);
};
