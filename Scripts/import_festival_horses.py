"""Create cooked equine variants with full original slot bindings and verify their clips."""
from pathlib import Path
import sys,json
import unreal as u
root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
sys.path.insert(0,str(root/"Scripts"))
from import_event_field import import_one,save
from rig_materials import bind_rig_materials
src=root/"ArtSource/FestivalHorses";env=root/"ArtSource/EventField/Geometry"
dest="/Game/Characters/FestivalHorses"
gear=["ParadeBody","ParadeHead","ParadeLeg","SaddleNumber","MeadowTurf","TerracePlanter","BroadcastShelter",
      "FestivalPennants","GoldBeat","DrumBody","MatadorCloth","EquinePad","Petal","RoseMask","RoseWrap","RegentMane",
      "GoldRegent","HighBars","TurboFairing"]+["FestivalTurf"+format(i,"02d") for i in range(12)]

def import_cast(install_gear=True,variants=("Limo","Tower","Pony")):
    summary={"species":{},"variants":{},"geometry":gear,"ok":False}
    spec=json.loads((root/"ArtSource/RigLab/materials.json").read_text("utf-8-sig"))
    mat={n:u.EditorAssetLibrary.load_asset("/Game/Characters/RigLab/Materials/M_Rig_"+format(i,"02d")) for i,n in enumerate(spec)}
    turfroot="/Game/Environment/EventField/"
    for name in variants:
        mesh=import_one(src/(name+".fbx"),dest,u.SkeletalMesh)
        roles=bind_rig_materials(mesh,mat,spec);save(mesh)
        sk=mesh.get_editor_property("skeleton");save(sk)
        comp=u.SkeletalMeshComponent();comp.set_skinned_asset_and_update(mesh)
        for anchor in ("PhotoNose","Horse_Head","prop_saddle","Horse_Hoof_L"):
            if not comp.does_socket_exist(anchor):raise ValueError((name,anchor))
        times={}
        for clip in ("Idle","Gallop"):
            options = {"sample_rate":48} if name=="Tower" else {}
            anim=import_one(src/(name+clip+".fbx"),dest,u.AnimSequence,sk,**options)
            if anim.get_editor_property("skeleton")!=sk or anim.get_play_length()<.3:raise ValueError(anim)
            save(anim);times[clip]=anim.get_play_length()
        summary["variants"][name]={"clips":times,"roles":roles}
    if "Tower" in variants:
        tex=import_one(src/"TowerCoat.png",dest,u.Texture2D);save(tex)
    task=u.AssetImportTask();task.filename=str(src/"TrunkHorseMask.fbx");task.destination_path=dest
    task.destination_name="TrunkHorseMask";task.automated=True;task.replace_existing=True;task.save=False
    options=u.FbxImportUI();options.automated_import_should_detect_type=False
    options.mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH;options.import_as_skeletal=False
    options.import_materials=False;options.import_textures=False;options.static_mesh_import_data.combine_meshes=True
    options.static_mesh_import_data.import_uniform_scale=1.
    task.factory=u.FbxFactory();task.options=options;u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    face,=[x for x in task.get_objects() if isinstance(x,u.StaticMesh)]
    for i,slot in enumerate(face.get_editor_property("static_materials")):
        slotname=str(slot.get_editor_property("imported_material_slot_name"))
        if slotname not in mat:raise ValueError((face,slotname))
        face.set_material(i,mat[slotname])
    length=face.get_bounds().box_extent.x*2.
    if not 60.<length<75.:raise ValueError(("Trunk horse head in centimetres",length))
    save(face);summary["horseMask"]=face.get_path_name();summary["maskLengthCm"]=length
    for animal in ("Bell","Tempo","Tuba"):
        p="/Game/Characters/EventField/"+animal
        skel=u.EditorAssetLibrary.load_asset(p).get_editor_property("skeleton")
        clips={}
        for clip in ("Idle","Run"):
            anim=u.EditorAssetLibrary.load_asset(p+clip)
            if anim.get_editor_property("skeleton")!=skel:raise ValueError(anim)
            clips[clip]=anim.get_play_length()
        summary["species"][animal]={"clips":clips}
    if install_gear:
        for name in gear:
            # The mown field and arena furnishings are already saved and bound into the native map.
            if name.startswith("FestivalTurf") or name in ("ParadeBody","ParadeHead","ParadeLeg","SaddleNumber",
                   "MeadowTurf","TerracePlanter","BroadcastShelter","FestivalPennants","GoldBeat"):continue
            mesh=u.StadiumWorkshop.import_park_mesh(str(env/(name+".json")),turfroot+name)
            if not mesh:raise ValueError(name)
            save(mesh)
        from import_derby_manes import apply_manes
        apply_manes()
    summary["ok"]=True
    receipt=root/"Saved/Workshop/reference-cast.json"
    if len(variants)<3 and receipt.is_file():
        prev=json.loads(receipt.read_text("utf8"));prev["variants"].update(summary["variants"]);summary["variants"]=prev["variants"]
    receipt.write_text(json.dumps(summary,indent=2)+"\n","utf8")
    u.log("FESTIVAL_HORSES_IMPORTED")
if __name__ in ("__main__","builtins"):import_cast()
