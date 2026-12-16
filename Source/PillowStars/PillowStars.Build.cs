using System.IO;
using UnrealBuildTool;

public class PillowStars : ModuleRules
{
    public PillowStars(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        // Private helper names are scoped to individual translation units in this module.
        bUseUnity = false;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new[]
        {
            "InputCore", "EnhancedInput", "HeadMountedDisplay", "XRBase",
            "OpenXRHMD", "PICOOpenXRPassthrough", "Slate", "SlateCore", "UMG",
            "MeshDescription", "StaticMeshDescription", "AudioExtensions"
        });
        if (Target.Platform == UnrealTargetPlatform.Android)
        {
            PrivateDependencyModuleNames.Add("AndroidPermission");
            // Use matching OpenXR headers in all translation units, including unity builds.
            string picoLoaderModule = GetModuleDirectory("PICOOpenXRLoader");
            PrivateIncludePaths.Add(Path.Combine(picoLoaderModule, "PICOOpenXRLoader", "include"));
            // UBT deduplicates receipt paths and runs the first occurrence. Apply our manifest change after PICO's.
            string picoPluginPath = Utils.MakePathRelativeTo(picoLoaderModule, Target.RelativeEnginePath);
            AdditionalPropertiesForReceipt.Add("AndroidPlugin", Path.Combine(picoPluginPath, "PICOMobile_APL.xml"));
            AdditionalPropertiesForReceipt.Add("AndroidPlugin", Path.Combine(ModuleDirectory, "PillowStarsSceneScan_APL.xml"));
            AddEngineThirdPartyPrivateStaticDependencies(Target, "OpenXR");
        }
    }
}
