using UnrealBuildTool;

public class PillowStarsTarget : TargetRules
{
    public PillowStarsTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V5;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_6;
        ExtraModuleNames.Add("PillowStars");
    }
}
