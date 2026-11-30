"""UE 5.6 editor import for the festival's refined shared rigs and four gait cycles."""
import json
import sys
from pathlib import Path
import unreal as u

root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
sys.path.insert(0,str(root/"Scripts"))
from import_event_field import import_one, save

def import_skins():
    art=root/"ArtSource/TrackSkins"
    dest="/Game/Characters/TrackSkins"
    report={}
    for label in ("Horse","Rider"):
        original=u.EditorAssetLibrary.load_asset("/Game/Characters/RigLab/"+label)
        skeleton=original.get_editor_property("skeleton")
        task=u.AssetImportTask()
        task.filename=str(art/("Track"+label+".fbx"));task.destination_path=dest
        task.automated=True;task.replace_existing=True;task.factory=u.FbxFactory()
        options=u.FbxImportUI();options.automated_import_should_detect_type=False
        options.mesh_type_to_import=u.FBXImportType.FBXIT_SKELETAL_MESH
        options.import_as_skeletal=True;options.import_mesh=True;options.import_animations=False
        options.import_materials=False;options.import_textures=False;options.create_physics_asset=False
        options.skeleton=skeleton
        options.skeletal_mesh_import_data.convert_scene_unit=True
        task.options=options
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        mesh,=[o for o in task.get_objects() if isinstance(o,u.SkeletalMesh)]
        def names(slots):return [str(s.get_editor_property("imported_material_slot_name")) for s in slots]
        old=original.get_editor_property("materials");slots=mesh.get_editor_property("materials")
        if set(names(old))!=set(names(slots)):raise ValueError((label,names(old),names(slots)))
        for i in ([0,2] if label=="Horse" else [0]):
            if names(old)[i]!=names(slots)[i]:raise ValueError(label+" dynamic colour slot")
        original_by_name=dict(zip(names(old),old))
        fixed=[]
        expected=[]
        for slot,name in zip(slots,names(slots)):
            material=original_by_name[name].get_editor_property("material_interface")
            if not material:raise ValueError((label,name,"source material is empty"))
            slot.set_editor_property("material_interface",material)
            fixed.append(slot)
            expected.append(material)
        mesh.set_editor_property("materials",fixed)
        actual=[s.get_editor_property("material_interface") for s in mesh.get_editor_property("materials")]
        if actual!=expected:raise ValueError(label+" material binding failed")
        if mesh.skeleton!=skeleton:raise ValueError(label+" skeleton mismatch")
        save(mesh);save(skeleton)
        probe=u.SkeletalMeshComponent();probe.set_skinned_asset_and_update(mesh)
        expected=json.loads((art/"deformation.json").read_text())[label]["weighted_vertices"]
        if not all(probe.does_socket_exist("Flex_"+joint) for joint in expected):raise ValueError(label+" lost skin joints")
        clips={}
        for gait in ("Idle","Gallop"):
            name="Track"+label+gait
            clip=import_one(art/(name+".fbx"),dest,u.AnimSequence,skeleton,sample_rate=96)
            reference=u.EditorAssetLibrary.load_asset("/Game/Characters/RigLab/"+label+gait)
            if abs(clip.get_play_length()-reference.get_play_length())>.0005:raise ValueError((name,clip.get_play_length(),reference.get_play_length()))
            save(clip);clips[gait]=clip.get_play_length()
        report[label]=dict(mesh=mesh.get_path_name(),joints=len(expected),materials=[m.get_path_name() for m in actual],clips=clips)
    (root/"Saved/Workshop/track-skins.json").write_text(json.dumps(report,indent=2),encoding="utf8")
    u.log("TRACK_SKINS_SAVED "+str(report))

if __name__ in ("__main__","builtins"):import_skins()
