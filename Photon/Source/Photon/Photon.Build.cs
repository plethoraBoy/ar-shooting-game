using UnrealBuildTool;

public class Photon : ModuleRules
{
	public Photon(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore",
			"UMG", "Slate", "SlateCore",
			"EnhancedInput", "AugmentedReality",
			"HTTP", "Json", "JsonUtilities"
		});
	}
}
