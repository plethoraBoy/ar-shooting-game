using UnrealBuildTool;
using System.Collections.Generic;

public class PhotonTarget : TargetRules
{
	public PhotonTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Photon");
	}
}
