"""Focused UE 5.6 editor import. Operates only on festival content and bindings."""
import json
import traceback
from pathlib import Path
import unreal as u

root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
src=root/"ArtSource/EventField"
lib=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
ml=u.MaterialEditingLibrary
folder="/Game/Characters/EventField"
report={"species":{},"geometry":[]}

def save(obj):
    if not lib.save_loaded_asset(obj,False):raise RuntimeError("Save failed "+obj.get_path_name())

def import_one(path,destination,kind,skeleton=None,sample_rate=24):
    task=u.AssetImportTask();task.filename=str(path);task.destination_path=destination
    task.destination_name=path.stem;task.automated=True;task.replace_existing=True;task.save=False
    if path.suffix==".fbx":
        f=u.FbxImportUI()
        f.automated_import_should_detect_type=False
        f.mesh_type_to_import=u.FBXImportType.FBXIT_ANIMATION if skeleton else u.FBXImportType.FBXIT_SKELETAL_MESH
        f.import_as_skeletal=True;f.import_mesh=not skeleton;f.import_animations=bool(skeleton)
        f.import_materials=False;f.import_textures=False;f.create_physics_asset=False
        if skeleton:f.skeleton=skeleton
        data=f.anim_sequence_import_data if skeleton else f.skeletal_mesh_import_data
        data.convert_scene=True;data.convert_scene_unit=True
        if skeleton:
            data.set_editor_property("use_default_sample_rate",False)
            data.set_editor_property("custom_sample_rate",sample_rate)
        task.options=f;task.factory=u.FbxFactory()
    tools.import_asset_tasks([task]);found=[x for x in task.get_objects() if isinstance(x,kind)]
    if len(found)!=1:raise ValueError((path.name,task.imported_object_paths))
    return found[0]

def mat(name,spec):
    path=folder+"/Materials/"+name
    m=lib.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(name,folder+"/Materials",u.Material,u.MaterialFactoryNew())
    ml.delete_all_material_expressions(m)
    m.set_editor_property("used_with_skeletal_mesh",True)
    m.set_editor_property("two_sided",bool(spec["masked"]))
    m.set_editor_property("blend_mode",u.BlendMode.BLEND_MASKED if spec["masked"] else u.BlendMode.BLEND_OPAQUE)
    for ch in ("base","normal"):
        if ch not in spec:continue
        tex=import_one(src/"Textures"/spec[ch],folder+"/Textures",u.Texture2D)
        if ch=="normal":
            tex.set_editor_property("compression_settings",u.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("flip_green_channel",True);tex.set_editor_property("srgb",False)
        save(tex)
        node=ml.create_material_expression(m,u.MaterialExpressionTextureSample,-420,0 if ch=="base" else 220)
        node.set_editor_property("texture",tex)
        node.set_editor_property("sampler_type",u.MaterialSamplerType.SAMPLERTYPE_COLOR if ch=="base" else u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        ml.connect_material_property(node,"RGB",u.MaterialProperty.MP_BASE_COLOR if ch=="base" else u.MaterialProperty.MP_NORMAL)
        if ch=="base" and spec["masked"]:ml.connect_material_property(node,"A",u.MaterialProperty.MP_OPACITY_MASK)
    rough=ml.create_material_expression(m,u.MaterialExpressionConstant,-220,400);rough.set_editor_property("r",.79)
    ml.connect_material_property(rough,"",u.MaterialProperty.MP_ROUGHNESS)
    ml.recompile_material(m);save(m)
    return m

def import_all():
    active={"Bell","Tempo","Tuba"}
    for row in json.loads((src/"bindings.json").read_text("utf8")):
        if row["label"] not in active:continue
        name=row["label"];mats={n:mat(n,d) for n,d in row["materials"].items()}
        mesh=import_one(src/(name+".fbx"),folder,u.SkeletalMesh)
        slots=list(mesh.get_editor_property("materials"))
        for slot in slots:
            label=str(slot.get_editor_property("imported_material_slot_name"))
            if label not in mats:raise ValueError((name,label,list(mats)))
            slot.set_editor_property("material_interface",mats[label])
        mesh.set_editor_property("materials",slots);save(mesh)
        sk=mesh.get_editor_property("skeleton");save(sk)
        probe=u.SkeletalMeshComponent();probe.set_skinned_asset_and_update(mesh)
        for bone in ["PhotoNose","EventSeat",*["EventFoot"+str(i) for i in range(4)]]:
            if not probe.does_socket_exist(bone):raise ValueError((name,bone))
        clips={}
        for suffix in ("Idle","Run"):
            anim=import_one(src/(name+suffix+".fbx"),folder,u.AnimSequence,sk)
            if anim.get_editor_property("skeleton")!=sk or anim.get_play_length()<=.16:raise ValueError(anim)
            save(anim);clips[suffix]=anim.get_play_length()
        report["species"][name]={"materials":list(mats),"clips":clips}
    geo=src/"Geometry"
    import sys
    sys.path.insert(0,str(root/"Scripts"))
    from import_festival_horses import gear
    for path in [geo/(n+".json") for n in gear]:
        mesh=u.StadiumWorkshop.import_park_mesh(str(path),"/Game/Environment/EventField/"+path.stem)
        if not mesh:raise ValueError(str(path))
        save(mesh);report["geometry"].append(path.stem)
    report["ok"]=True

if __name__ in ("__main__","builtins"):
    try:import_all()
    except Exception:
        report["ok"]=False;report["error"]=traceback.format_exc();u.log_error(report["error"]);raise
    finally:
        dest=root/"Saved/Workshop/event-art-import.json";dest.parent.mkdir(exist_ok=True,parents=True)
        dest.write_text(json.dumps(report,indent=2)+"\n",encoding="utf8")
