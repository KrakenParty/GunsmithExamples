#include "GunsmithExamplesEditor.h"

#include "AssetTypeActions_LyraContextEffectsLibrary.h"
#include "Misc/EngineVersionComparison.h"

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)
#include "Engine/Engine.h"
#include "Misc/CoreDelegates.h"
#include "Tests/GunsmithTestSession.h"
#include "Tests/GunsmithTestToolset.h"
#include "ToolsetRegistry/UToolsetRegistry.h"
#endif

#define LOCTEXT_NAMESPACE "FGunsmithExamplesEditorModule"

void FGunsmithExamplesEditorModule::StartupModule()
{
	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	TSharedRef<FAssetTypeActions_LyraContextEffectsLibrary> AssetAction = MakeShared<FAssetTypeActions_LyraContextEffectsLibrary>();
	LyraContextEffectsLibraryAssetAction = AssetAction;
	AssetTools.RegisterAssetTypeActions(AssetAction);
	
#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)
	// The toolset registry is only ready once the engine has initialized
	if (GEngine && GEngine->IsInitialized())
	{
		RegisterToolsets();
	}
	else
	{
		PostEngineInitHandle = FCoreDelegates::GetOnPostEngineInit().AddRaw(this, &FGunsmithExamplesEditorModule::RegisterToolsets);
	}
#endif
}

void FGunsmithExamplesEditorModule::ShutdownModule()
{
#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)
	FCoreDelegates::GetOnPostEngineInit().Remove(PostEngineInitHandle);
	FGunsmithTestSession::Shutdown();
	
	if (UObjectInitialized())
	{
		UToolsetRegistry::UnregisterToolsetClass(UGunsmithTestToolset::StaticClass());
	}
#endif
}

void FGunsmithExamplesEditorModule::RegisterToolsets()
{
#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 8, 0)
	UToolsetRegistry::RegisterToolsetClass(UGunsmithTestToolset::StaticClass());
#endif
}

#undef LOCTEXT_NAMESPACE
    
IMPLEMENT_MODULE(FGunsmithExamplesEditorModule, GunsmithExamplesEditor)