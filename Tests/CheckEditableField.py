"""Open the saved stadium map and verify the final 7/8 source assets from UE editor."""
from pathlib import Path
import json
import unreal as ue

project=Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
report={"engine":ue.SystemLibrary.get_engine_version(), "assets":[]}
map_path="/Game/Maps/DerbyPark"
levels=ue.get_editor_subsystem(ue.LevelEditorSubsystem)
assert levels.load_level(map_path), map_path
world=ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
assert world.get_path_name()==map_path+".DerbyPark", world.get_path_name()
actors=ue.get_editor_subsystem(ue.EditorActorSubsystem).get_all_level_actors()
park,=[a for a in actors if a.get_class().get_name()=="DerbyPark"]
groups=park.get_components_by_class(ue.HierarchicalInstancedStaticMeshComponent)
geometry={}
for group in groups:
    mesh=group.get_editor_property("static_mesh")
    if mesh:
        geometry[mesh.get_name()]=geometry.get(mesh.get_name(),0)+group.get_instance_count()
assert len([n for n in geometry if n.startswith("FestivalTurf")])==12, geometry.keys()
assert geometry["FestivalPennants"]>0 and geometry["BroadcastShelter"]>0
report["map"]={"path":world.get_path_name(), "park_actor":park.get_actor_label(),
               "placed_actors":len(actors),"instanced_mesh_types":len(geometry),
               "instance_count":sum(geometry.values()),"turf_sections":12}

def verify(path,expected_type):
    asset=ue.EditorAssetLibrary.load_asset(path)
    assert isinstance(asset,expected_type),(path,expected_type)
    row={"path":asset.get_path_name(),"class":asset.get_class().get_name()}
    report["assets"].append(row)
    return asset,row

duet="/Game/Characters/DuetHorse/"
tower="/Game/Characters/FestivalHorses/"
for name in ("DuetFront","DuetRear","DuetPilot","DuetPilotHead","DuetRein"):
    mesh,row=verify(duet+name,ue.StaticMesh)
    slots=mesh.get_editor_property("static_materials")
    assert all(mesh.get_material(i) for i in range(len(slots))),name
    row.update(lod0_vertices=mesh.get_num_vertices(0),lod0_triangles=mesh.get_num_triangles(0),
               material_slots=len(slots))
    assert row["lod0_vertices"]>0 and row["lod0_triangles"]>0,name

def verify_rig(folder,name,clips,joints):
    mesh,row=verify(folder+name,ue.SkeletalMesh)
    skeleton,_=verify(folder+name+"_Skeleton",ue.Skeleton)
    assert mesh.get_editor_property("skeleton")==skeleton,name
    component=ue.SkeletalMeshComponent()
    component.set_skinned_asset_and_update(mesh)
    assert all(component.does_socket_exist(bone) for bone in joints),(name,joints)
    row["checked_joints"]=joints
    for clip in clips:
        animation,clip_row=verify(folder+clip,ue.AnimSequence)
        assert animation.get_editor_property("skeleton")==skeleton,clip
        duration=animation.get_play_length()
        assert duration>0,clip
        clip_row["seconds"]=round(duration,4)
        if clip.endswith("Fall"):
            assert abs(duration-6.8)<.001,clip

verify_rig(duet,"DuetRunner",["DuetWait","DuetSprint","DuetFrontFall","DuetRearFall"],
           ["head","hip","foot_L","foot_R","hand_L","hand_R"])
verify_rig(tower,"Tower",["TowerIdle","TowerGallop"],
           [f"Horse_{part}_{side}" for side in ("L","R")
            for part in ("shoulder","upperarm","Arm","Forearm","Hand","Hoof")])
verify(tower+"TowerCoat",ue.Texture2D)
report["passed"]=True
target=project/"Saved/Workshop/sw16-editor-field.json"
target.parent.mkdir(exist_ok=True,parents=True)
target.write_text(json.dumps(report,ensure_ascii=False,indent=2)+"\n","utf8")
ue.log(f"SW16_EDITOR_FIELD_PASS map={world.get_path_name()} assets={len(report['assets'])} "
       f"instances={report['map']['instance_count']}")
