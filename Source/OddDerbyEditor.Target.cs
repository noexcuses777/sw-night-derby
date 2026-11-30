using UnrealBuildTool;
public class OddDerbyEditorTarget : TargetRules
{
    public OddDerbyEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V5;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_6;
        ExtraModuleNames.AddRange(new string[] {"OddDerby", "DerbyWorkshop"});
    }
}
