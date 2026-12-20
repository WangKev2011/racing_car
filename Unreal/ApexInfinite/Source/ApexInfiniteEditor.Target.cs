using UnrealBuildTool;

public class ApexInfiniteEditorTarget : TargetRules
{
    public ApexInfiniteEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("ApexInfinite");
    }
}
