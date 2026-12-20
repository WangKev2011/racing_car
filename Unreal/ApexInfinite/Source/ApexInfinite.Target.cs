using UnrealBuildTool;

public class ApexInfiniteTarget : TargetRules
{
    public ApexInfiniteTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("ApexInfinite");
    }
}
