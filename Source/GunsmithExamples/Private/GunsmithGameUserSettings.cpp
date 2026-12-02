// Copyright Kraken Party Limited. All Rights Reserved.


#include "GunsmithGameUserSettings.h"

#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"

static constexpr int32 GLowScalabilityLevel = 1;
static constexpr int32 GHighScalabilityLevel = 3;
static constexpr int32 GCurrentGunsmithSettingsVersion = 3;
static constexpr float GDefaultFrameRateLimit = 120.0f;

void UGunsmithGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	
	SetOverallScalabilityLevel(GLowScalabilityLevel);
	SetFrameRateLimit(GDefaultFrameRateLimit);
	GunsmithSettingsVersion = GCurrentGunsmithSettingsVersion;
}

void UGunsmithGameUserSettings::LoadSettings(bool bForceReload)
{
	Super::LoadSettings(bForceReload);
	
	if (GunsmithSettingsVersion < GCurrentGunsmithSettingsVersion)
	{
		if (GunsmithSettingsVersion < 1)
		{
			ApplyLowPreset();
		}
		
		if (GunsmithSettingsVersion < 2)
		{
			SetFrameRateLimit(GDefaultFrameRateLimit);
		}
		
		// Low's resolution changed to 100%, so reapply it over the saved value
		if (GunsmithSettingsVersion < 3 && GetGraphicsPreset() == EGunsmithGraphicsPreset::Low)
		{
			ApplyLowPreset();
		}
		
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
	
	// Displacement is baked into the PCG meshes, so runtime tessellation is only needed in the editor.
	// Changing this recreates all render state, so only set it when it differs
	IConsoleVariable* TessellationCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Nanite.Tessellation"));
	if (!GIsEditor && TessellationCVar && TessellationCVar->GetInt() != 0)
	{
		TessellationCVar->Set(0, ECVF_SetByGameSetting);
	}
}

void UGunsmithGameUserSettings::ValidateSettings()
{
	// New users fail the engine's version check, which reloads ScalabilityQuality from the applied levels and drops the Low default
	const bool bWasVersionValid = IsVersionValid();
	
	Super::ValidateSettings();
	
	if (!bWasVersionValid)
	{
		ApplyLowPreset();
	}
}

void UGunsmithGameUserSettings::ApplyLowPreset()
{
	SetOverallScalabilityLevel(GLowScalabilityLevel);
	
	// SaveSettings and ValidateSettings read the applied levels rather than ScalabilityQuality, so apply it now.
	// The editor's viewport uses these levels too, so leave them alone there
	if (!GIsEditor)
	{
		Scalability::SetQualityLevels(ScalabilityQuality);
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
	return Scalability::GetQualityLevels().GetMinQualityLevel() >= GHighScalabilityLevel ? EGunsmithGraphicsPreset::High : EGunsmithGraphicsPreset::Low;
}

void UGunsmithGameUserSettings::ToggleGraphicsPreset()
{
	SetGraphicsPreset(GetGraphicsPreset() == EGunsmithGraphicsPreset::High ? EGunsmithGraphicsPreset::Low : EGunsmithGraphicsPreset::High);
}
