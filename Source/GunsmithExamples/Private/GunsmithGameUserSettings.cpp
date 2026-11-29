// Copyright Kraken Party Limited. All Rights Reserved.


#include "GunsmithGameUserSettings.h"

#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"

static constexpr int32 GLowScalabilityLevel = 1;
static constexpr int32 GHighScalabilityLevel = 3;
static constexpr int32 GCurrentGunsmithSettingsVersion = 1;

void UGunsmithGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	
	SetOverallScalabilityLevel(GLowScalabilityLevel);
	GunsmithSettingsVersion = GCurrentGunsmithSettingsVersion;
}

void UGunsmithGameUserSettings::LoadSettings(bool bForceReload)
{
	Super::LoadSettings(bForceReload);
	
	if (GunsmithSettingsVersion < GCurrentGunsmithSettingsVersion)
	{
		SetOverallScalabilityLevel(GLowScalabilityLevel);
		GunsmithSettingsVersion = GCurrentGunsmithSettingsVersion;
		SaveSettings();
	}
}

void UGunsmithGameUserSettings::ApplyNonResolutionSettings()
{
	Super::ApplyNonResolutionSettings();
	
	// r.Nanite.MaxPixelsPerEdge isn't flagged as a scalability cvar, so it can't be set from DefaultScalability.ini
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Nanite.MaxPixelsPerEdge")))
	{
		CVar->Set(ScalabilityQuality.ViewDistanceQuality < 2 ? 2.0f : 1.0f, ECVF_SetByGameSetting);
	}
}

UGunsmithGameUserSettings* UGunsmithGameUserSettings::GetGunsmithGameUserSettings()
{
	return GEngine ? Cast<UGunsmithGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

void UGunsmithGameUserSettings::SetGraphicsPreset(EGunsmithGraphicsPreset Preset)
{
	SetOverallScalabilityLevel(Preset == EGunsmithGraphicsPreset::High ? GHighScalabilityLevel : GLowScalabilityLevel);
	ApplySettings(false);
}

EGunsmithGraphicsPreset UGunsmithGameUserSettings::GetGraphicsPreset() const
{
	return GetOverallScalabilityLevel() == GHighScalabilityLevel ? EGunsmithGraphicsPreset::High : EGunsmithGraphicsPreset::Low;
}

void UGunsmithGameUserSettings::ToggleGraphicsPreset()
{
	SetGraphicsPreset(GetGraphicsPreset() == EGunsmithGraphicsPreset::High ? EGunsmithGraphicsPreset::Low : EGunsmithGraphicsPreset::High);
}
