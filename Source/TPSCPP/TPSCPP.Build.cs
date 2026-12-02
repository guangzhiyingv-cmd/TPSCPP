// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class TPSCPP : ModuleRules
{
	public TPSCPP(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"OnlineSubsystem",
			"OnlineSubsystemSteam",
			"UMG",
			"Slate",
			"Niagara",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"ControlRig",
			"RigVM"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { "AnimationCore", "SlateCore", "MultiplayerSessions", "OnlineSubsystemUtils", "ApplicationCore" });

		if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.Add("UnrealEd");
        }

        PublicIncludePaths.AddRange(new string[] {
			"TPSCPP",
			"TPSCPP/Character",
			"TPSCPP/Components",
			"TPSCPP/Weapon",
			"TPSCPP/HUD",
			"TPSCPP/Damage",
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
