using UnrealBuildTool;

public class PillowStarsEditorTarget : TargetRules
{
    public PillowStarsEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V5;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_6;
        ExtraModuleNames.Add("PillowStars");
    }
}
