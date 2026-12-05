using UnrealBuildTool;

public class PillowStars : ModuleRules
{
    public PillowStars(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new[]
        {
            "InputCore", "EnhancedInput", "HeadMountedDisplay", "XRBase",
            "OpenXRHMD", "PICOOpenXRPassthrough", "Slate", "SlateCore", "UMG",
            "MeshDescription", "StaticMeshDescription"
        });
        if (Target.Platform == UnrealTargetPlatform.Android)
        {
            AddEngineThirdPartyPrivateStaticDependencies(Target, "OpenXR");
        }
    }
}
