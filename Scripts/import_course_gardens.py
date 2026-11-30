"""Bind the authored border planting and grass grade into the open UE5.6 arena."""
import unreal as ue

from course_gardens import NEW_MESHES, SOURCE, TREES, planting_plan
from ground_finish import GROUND_TINTS, apply_ground_finish

ml=ue.MaterialEditingLibrary
lib=ue.EditorAssetLibrary
folder="/Game/Environment/Materials"


def garden_material(name, root_colour, tip_colour):
    path=folder+"/M_"+name
    mat=lib.load_asset(path) if lib.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_"+name,folder,ue.Material,ue.MaterialFactoryNew())
    ml.delete_all_material_expressions(mat)
    mat.set_editor_property("two_sided",True)
    mat.set_editor_property("used_with_instanced_static_meshes",True)
    uv=ml.create_material_expression(mat,ue.MaterialExpressionTextureCoordinate,-570,-70)
    height=ml.create_material_expression(mat,ue.MaterialExpressionComponentMask,-350,-40)
    height.set_editor_property("r",False)
    height.set_editor_property("g",True)
    ml.connect_material_expressions(uv,"",height,"")
    grade=ml.create_material_expression(mat,ue.MaterialExpressionLinearInterpolate,-40,-50)
    for colour,slot,y in ((root_colour,"A",90),(tip_colour,"B",240)):
        swatch=ml.create_material_expression(mat,ue.MaterialExpressionConstant3Vector,-340,y)
        swatch.set_editor_property("constant",ue.LinearColor(*colour,1))
        ml.connect_material_expressions(swatch,"",grade,slot)
    ml.connect_material_expressions(height,"",grade,"Alpha")
    ml.connect_material_property(grade,"",ue.MaterialProperty.MP_BASE_COLOR)
    for prop,value,y in ((ue.MaterialProperty.MP_ROUGHNESS,.88,350),(ue.MaterialProperty.MP_SPECULAR,.16,445)):
        node=ml.create_material_expression(mat,ue.MaterialExpressionConstant,-80,y)
        node.set_editor_property("r",value)
        ml.connect_material_property(node,"",prop)
    ml.recompile_material(mat)
    if not lib.save_loaded_asset(mat,False):raise RuntimeError("Could not save "+path)


def install(park):
    for name in ("Turf","Lawn","LawnLight"):
        mat=lib.load_asset(folder+"/M_"+name)
        if not mat:raise RuntimeError("Missing turf material "+name)
        apply_ground_finish(mat,name)
        ml.recompile_material(mat)
        if not lib.save_loaded_asset(mat,False):raise RuntimeError("Could not save "+name)
    garden_material("MeadowBlade",(.024,.069,.014),(.182,.299,.079))
    garden_material("MeadowCream",(.412,.331,.094),(.747,.713,.528))
    lod=ue.get_default_object(ue.StaticMeshEditorSubsystem)
    reduction=ue.StaticMeshReductionOptions(False,[ue.StaticMeshReductionSettings(1.,1.),
        ue.StaticMeshReductionSettings(.51,.085),ue.StaticMeshReductionSettings(.23,.036)])
    meshes={name:lib.load_asset("/Game/Environment/Geometry/"+name) for name in TREES}
    # Larger crowns fill more screen space than border grasses. Retain the full
    # foliage silhouette close to the rail, reducing alpha-card overdraw at the horizon.
    canopy=ue.StaticMeshReductionOptions(False,[ue.StaticMeshReductionSettings(1.,1.),
        ue.StaticMeshReductionSettings(.56,.135),ue.StaticMeshReductionSettings(.27,.061)])
    for name,obj in meshes.items():
        if not obj:raise RuntimeError("Missing native tree "+name)
        if lod.get_lod_count(obj)!=3:
            if lod.set_lods(obj,canopy)!=3 or not lib.save_loaded_asset(obj,False):
                raise RuntimeError("Could not build tree LODs "+name)
    for name in NEW_MESHES:
        obj=ue.StadiumWorkshop.import_park_mesh(str(SOURCE/(name+".json")),"/Game/Environment/EventField/"+name)
        if not obj or lod.set_lods(obj,reduction)!=3:raise RuntimeError("Three foliage LODs required: "+name)
        if not lib.save_loaded_asset(obj,False):raise RuntimeError("Could not save "+name)
        meshes[name]=obj
    rows=planting_plan()
    park.modify()
    for (band,name),places in sorted(rows.items()):
        tag="SWGarden"+band
        poses=[ue.Transform(location=ue.Vector(x*100,y*100,z*100),rotation=ue.Rotator(yaw=a),
                            scale=ue.Vector(sx,sy,sz)) for x,y,z,a,sx,sy,sz in places]
        before=set(park.get_components_by_class(ue.HierarchicalInstancedStaticMeshComponent))
        existing=[g for g in before if tag in [str(t) for t in g.get_editor_property("component_tags")]
                  and g.get_editor_property("static_mesh")==meshes[name]]
        if not existing:
            park.add_park_group(meshes[name],poses)
            group,=set(park.get_components_by_class(ue.HierarchicalInstancedStaticMeshComponent))-before
        else:
            group,=existing
            group.modify();group.clear_instances();group.add_instances(poses,False,False,False)
        group.modify()
        group.set_editor_property("component_tags",[tag])
        group.set_collision_enabled(ue.CollisionEnabled.NO_COLLISION)
        bounds={"Woodland":(22500,41000),"Copse":(13500,29000),"Hedge":(7000,13500),"Meadow":(3000,7900)}
        group.set_cull_distances(*bounds[band])
        group.set_cast_shadow(band=="Copse")
    return rows


def inspect(park,rows):
    actual={}
    originals=0
    for c in park.get_components_by_class(ue.HierarchicalInstancedStaticMeshComponent):
        name=c.get_editor_property("static_mesh").get_name()
        tags=c.get_editor_property("component_tags")
        if name in TREES and not any(str(t).startswith("SWGarden") for t in tags):
            originals+=c.get_instance_count()
        for tag in tags:
            band=str(tag)
            if not band.startswith("SWGarden"):continue
            key=(band[8:],name)
            if key in actual:raise ValueError(("Duplicate garden group",key))
            actual[key]=c.get_instance_count()
    expected={key:len(data) for key,data in rows.items()}
    if actual!=expected:raise ValueError((expected,actual))
    if originals<1:raise ValueError("Original tree groups missing from saved map")
    lod=ue.get_default_object(ue.StaticMeshEditorSubsystem)
    for name in NEW_MESHES:
        if lod.get_lod_count(lib.load_asset("/Game/Environment/EventField/"+name))!=3:raise ValueError(name)
    tree_lods={name:lod.get_lod_count(lib.load_asset("/Game/Environment/Geometry/"+name)) for name in TREES}
    if set(tree_lods.values())!={3}:raise ValueError(tree_lods)
    return {"newTrees":sum(actual[k] for k in actual if k[1] in TREES),"originalTrees":originals,
            "hedgeGroups":actual["Hedge","CourseHedgerow"],"grassGroups":actual["Meadow","CourseSedges"],
            "wildflowerGroups":actual["Meadow","CourseWildflowers"],
            "groups":{"/".join(key):v for key,v in sorted(actual.items())},
            "lodCountPerNewMesh":3,"nativeTreeLODs":tree_lods,
            "linearTurfTint":{n:GROUND_TINTS[n] for n in ("Turf","Lawn","LawnLight")}}
