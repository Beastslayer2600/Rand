// Copyright Fortitudo Studio. All Rights Reserved.

using UnrealBuildTool;

public class RAND : ModuleRules
{
	public RAND(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"ChaosVehicles", "ChaosVehiclesCore",
			"PhysicsCore",
			"ProceduralMeshComponent",
			"UMG",
			"Slate",
			"SlateCore",
			"AIModule",
			"AnimationCore",
			"NavigationSystem",
			"GameplayTasks",
			"AudioMixer",
			"RHI"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });
	}
}
