using UnrealBuildTool;
public class DerbyWorkshop : ModuleRules
{
    public DerbyWorkshop(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] {"Core","CoreUObject","Engine"});
        PrivateDependencyModuleNames.AddRange(new string[] {"Json","UnrealEd","AssetRegistry","MeshDescription","StaticMeshDescription","PhysicsCore"});
    }
}
