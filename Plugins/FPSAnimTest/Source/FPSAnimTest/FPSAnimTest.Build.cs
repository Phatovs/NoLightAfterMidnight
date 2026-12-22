using UnrealBuildTool;

public class FPSAnimTest : ModuleRules
{
	public FPSAnimTest(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "AnimationCore", "Landscape", "InputCore", "AssetRegistry", "NavigationSystem" });
	}
}
