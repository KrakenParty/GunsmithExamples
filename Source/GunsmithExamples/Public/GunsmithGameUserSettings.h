// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "GunsmithGameUserSettings.generated.h"

UENUM(BlueprintType)
enum class EGunsmithGraphicsPreset : uint8
{
	Low,
	High
};

/**
 *	Game user settings that default to the Low graphics preset so demo builds run on older machines
 */
UCLASS()
class GUNSMITHEXAMPLES_API UGunsmithGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()
	
public:
	// UGameUserSettings Begin
	virtual void SetToDefaults() override;
	virtual void LoadSettings(bool bForceReload = false) override;
	virtual void ApplyNonResolutionSettings() override;
	virtual void ValidateSettings() override;
	// UGameUserSettings End
	
	UFUNCTION(BlueprintPure, Category="Settings", meta=(DisplayName="Get Gunsmith Game User Settings"))
	static UGunsmithGameUserSettings* GetGunsmithGameUserSettings();
	
	// Applies and saves the preset
	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetGraphicsPreset(EGunsmithGraphicsPreset Preset);
	
	UFUNCTION(BlueprintPure, Category="Settings")
	EGunsmithGraphicsPreset GetGraphicsPreset() const;
	
	UFUNCTION(BlueprintCallable, Category="Settings")
	void ToggleGraphicsPreset();
	
private:
	void ApplyLowPreset();
	
	// Settings saved by older builds predate the Low default and the frame rate cap, so those are applied once
	UPROPERTY(Config)
	int32 GunsmithSettingsVersion = 0;
};
