using UnrealBuildTool;

public class ApexInfinite : ModuleRules
{
    public ApexInfinite(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "RenderCore", "RHI" });
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent", "AudioMixer", "Slate", "SlateCore" });
    }
}
