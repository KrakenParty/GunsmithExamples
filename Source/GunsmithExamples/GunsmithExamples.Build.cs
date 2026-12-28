// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class GunsmithExamples : ModuleRules
{
	public GunsmithExamples(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Default;
		
		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"Gunsmith",
				"GunsmithChaos",
				"GameplayTags",
				"Mover",
				"GameplayAbilities",
			}
		);
		
#if UE_5_7_OR_LATER
       PublicDependencyModuleNames.Add("ChaosMover");
#endif
			
		
		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"CoreUObject",
				"Engine",
				"Slate",
				"SlateCore",
				"Mover",
				"EnhancedInput",
				"InputCore",
				"UMG",
				"NetworkPrediction",
				"NetCore", 
				"OnlineSubsystem",
				"AIModule",
				"Sockets",
				"CommonLoadingScreen",
				"ModelViewViewModel", 
				"Niagara",
				"PhysicsCore",
				"DeveloperSettings",
				"Chaos"
			}
		);
	}
}
