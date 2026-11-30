using UnrealBuildTool;
public class OddDerby : ModuleRules
{
    public OddDerby(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        CppStandard = CppStandardVersion.Cpp20;
        bEnableExceptions = true;
        bUseUnity = false;
        PublicDependencyModuleNames.AddRange(new string[] {"Core","CoreUObject","Engine","InputCore"});
        PrivateDependencyModuleNames.AddRange(new string[] {
            "Json", "HTTP", "Slate", "SlateCore", "ApplicationCore", "UMG",
            "MovieSceneCapture", "ImageWrapper", "ImageCore", "RenderCore", "RHI", "ProceduralMeshComponent"
        });
    }
}
