"""Execute with UnrealEditor-Cmd -run=pythonscript. Success is recorded only after real editor saves."""
import json
import math
import os
from pathlib import Path
import runpy
import traceback
import unreal as ue

ROOT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
SRC = ROOT / "ArtSource"
LIB = ue.EditorAssetLibrary
TOOLS = ue.AssetToolsHelpers.get_asset_tools()
MAT = ue.MaterialEditingLibrary
LOG = ROOT / "Saved" / "Workshop"
LOG.mkdir(parents=True, exist_ok=True)
LEVEL = "/Game/Maps/DerbyPark"
reports = {"engine": ue.SystemLibrary.get_engine_version(), "assets": [], "map": None}

def save(obj):
    if not LIB.save_loaded_asset(obj, only_if_is_dirty=False):
        raise RuntimeError("에셋 저장 실패 " + obj.get_path_name())
    reports["assets"].append(obj.get_path_name())

def imported(path, folder, kind, options=None):
    task=ue.AssetImportTask()
    task.set_editor_property("filename", str(path))
    task.set_editor_property("destination_path",folder)
    task.set_editor_property("destination_name",path.stem)
    task.set_editor_property("automated",True)
    task.set_editor_property("replace_existing",True)
    task.set_editor_property("save",False)
    if options:
        task.set_editor_property("options",options)
        task.set_editor_property("factory",ue.FbxFactory())
    TOOLS.import_asset_tasks([task])
    found=[o for o in task.get_objects() if isinstance(o,kind)]
    if len(found)!=1:
        raise RuntimeError(f"{path.name} 기대 형식 {kind} / 실제 {task.imported_object_paths}")
    obj=found[0]
    save(obj)
    return obj

def expression(m, cls, x, y, prop, value):
    n=MAT.create_material_expression(m,cls,x,y)
    n.set_editor_property(prop,value)
    return n

def link(a,out,matpin):
    if not MAT.connect_material_property(a,out,matpin):raise RuntimeError(str(matpin))

def wire(a,out,b,sock):
    if not MAT.connect_material_expressions(a,out,b,sock):raise RuntimeError(str(sock))

def make_mat(folder,name):
    libpath=f"{folder}/{name}"
    m=LIB.load_asset(libpath) if LIB.does_asset_exist(libpath) else TOOLS.create_asset(name,folder,ue.Material,ue.MaterialFactoryNew())
    if not isinstance(m,ue.Material):raise ValueError(libpath)
    MAT.delete_all_material_expressions(m)
    return m

def scalar(m,key,val):
    pin=ue.MaterialProperty.MP_ROUGHNESS if key=="roughness" else ue.MaterialProperty.MP_METALLIC
    n=expression(m,ue.MaterialExpressionConstant,-400,180 if key=="roughness" else 300,"r",val)
    link(n,"",pin)

def texture(m,tex,sampler,x,y):
    e=expression(m,ue.MaterialExpressionTextureSample,x,y,"texture",tex)
    e.set_editor_property("sampler_type",sampler)
    return e

def finish_material(m):
    MAT.recompile_material(m);save(m)

def park_materials():
    scans={}
    ground_finish=runpy.run_path(str(ROOT/"Scripts/ground_finish.py"))
    folder="/Game/Environment/Scans"
    for row in json.loads((SRC/"Ground/sources.json").read_text("utf-8-sig")):
        tex=imported(SRC/"Ground"/row["file"],folder,ue.Texture2D)
        chan=row["channel"]
        if chan=="nor_dx":
            tex.set_editor_property("compression_settings",ue.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb",False)
        elif chan=="rough":
            tex.set_editor_property("srgb",False)
            tex.set_editor_property("compression_settings",ue.TextureCompressionSettings.TC_MASKS)
        save(tex);scans[(row["name"],chan)]=tex
    palette=json.loads((SRC/"Stadium/palette.json").read_text())
    for prop_materials in ("palette.json","CarrotPalette.json"):
        palette.update(json.loads((SRC/"Props"/prop_materials).read_text("utf-8-sig")))
    wear=imported(SRC/"Ground/TrackWear.png",folder,ue.Texture2D)
    wear.set_editor_property("srgb",False)
    wear.set_editor_property("compression_settings",ue.TextureCompressionSettings.TC_MASKS)
    save(wear)
    for name,values in palette.items():
        m=make_mat("/Game/Environment/Materials","M_"+name)
        m.set_editor_property("used_with_instanced_static_meshes",True)
        if name.startswith("Plant_"):
            leaf=imported(SRC/"Planting"/(name+".png"),folder,ue.Texture2D)
            n=texture(m,leaf,ue.MaterialSamplerType.SAMPLERTYPE_COLOR,-420,0)
            m.set_editor_property("blend_mode",ue.BlendMode.BLEND_MASKED);m.set_editor_property("two_sided",True)
            link(n,"RGB",ue.MaterialProperty.MP_BASE_COLOR);link(n,"A",ue.MaterialProperty.MP_OPACITY_MASK)
            scalar(m,"roughness",.87)
        elif name in ("Clay","Turf","Lawn","LawnLight"):
            source={"Clay":"raked_dirt","Turf":"leafy_grass","Lawn":"field_lawn","LawnLight":"field_lawn"}[name]
            for ch,smp,pin in (("diffuse","SAMPLERTYPE_COLOR","MP_BASE_COLOR"),("nor_dx","SAMPLERTYPE_NORMAL","MP_NORMAL"),("rough","SAMPLERTYPE_MASKS","MP_ROUGHNESS")):
                n=texture(m,scans[(source,ch)],getattr(ue.MaterialSamplerType,smp),-400,{"diffuse":0,"nor_dx":190,"rough":380}[ch])
                if ch=="diffuse":
                    grade=ground_finish["GROUND_TINTS"][name]
                    tint=expression(m,ue.MaterialExpressionConstant3Vector,-470,-160,"constant",ue.LinearColor(*grade,1))
                    multiply=MAT.create_material_expression(m,ue.MaterialExpressionMultiply,-150,0)
                    wire(n,"RGB",multiply,"A");wire(tint,"",multiply,"B")
                    if name=="Clay":
                        texcoord=expression(m,ue.MaterialExpressionTextureCoordinate,-710,-470,"u_tiling",1/24)
                        texcoord.set_editor_property("v_tiling",1/9)
                        marks=texture(m,wear,ue.MaterialSamplerType.SAMPLERTYPE_MASKS,-450,-360)
                        wire(texcoord,"",marks,"UVs")
                        layer=MAT.create_material_expression(m,ue.MaterialExpressionMultiply,80,0)
                        wire(multiply,"",layer,"A");wire(marks,"R",layer,"B")
                        multiply=layer
                    link(multiply,"",ue.MaterialProperty.MP_BASE_COLOR)
                else:link(n,"R" if ch=="rough" else "RGB",getattr(ue.MaterialProperty,pin))
            ground_finish["apply_ground_finish"](m,name)
        else:
            n=expression(m,ue.MaterialExpressionConstant3Vector,-400,0,"constant",ue.LinearColor(*values[:3],1))
            link(n,"",ue.MaterialProperty.MP_BASE_COLOR)
            scalar(m,"roughness",values[3]);scalar(m,"metallic",values[4])
        finish_material(m)

def character_materials():
    source=SRC/"RigLab"
    finish_surface=runpy.run_path(str(ROOT/"Scripts/ground_finish.py"))["set_fabric_specular"]
    spec=json.loads((source/"materials.json").read_text("utf-8-sig"))
    folder="/Game/Characters/RigLab"
    images={}
    for path in sorted((source/"Textures").glob("*.png")):
        t=imported(path,folder+"/Textures",ue.Texture2D)
        if any(v.get("normal")==path.name for v in spec.values()):
            t.set_editor_property("compression_settings",ue.TextureCompressionSettings.TC_NORMALMAP)
            t.set_editor_property("srgb",False)
            # The source maps are glTF +Y.
            t.set_editor_property("flip_green_channel",True)
            save(t)
        elif any(v.get("roughness_map")==path.name for v in spec.values()):
            t.set_editor_property("compression_settings",ue.TextureCompressionSettings.TC_MASKS)
            t.set_editor_property("srgb",False)
            save(t)
        images[path.name]=t
    slots={}
    for i,(name,s) in enumerate(spec.items()):
        m=make_mat(folder+"/Materials",f"M_Rig_{i:02}")
        m.set_editor_property("used_with_skeletal_mesh",True)
        if s.get("mask"):
            m.set_editor_property("blend_mode",ue.BlendMode.BLEND_MASKED);m.set_editor_property("two_sided",True)
        base=s.get("base")
        if base:
            if s.get("role")=="coat":
                src=expression(m,ue.MaterialExpressionTextureSampleParameter2D,-680,0,"texture",images[base])
                src.set_editor_property("parameter_name","CoatMap")
            else:src=texture(m,images[base],ue.MaterialSamplerType.SAMPLERTYPE_COLOR,-680,0)
            if s.get("mask"):link(src,"A",ue.MaterialProperty.MP_OPACITY_MASK)
        else:
            src=expression(m,ue.MaterialExpressionConstant3Vector,-680,0,"constant",ue.LinearColor(*s["rgb"],1))
        if s.get("role") in ("silk","cloth"):
            # Preserve local weave contrast while replacing the original garment colour.
            lum=MAT.create_material_expression(m,ue.MaterialExpressionDesaturation,-670,200)
            wire(src,"RGB" if base else "",lum,"")
            gray=expression(m,ue.MaterialExpressionConstant,-850,300,"r",1.)
            wire(gray,"",lum,"Fraction")
            tint=expression(m,ue.MaterialExpressionVectorParameter,-680,170,"parameter_name","EntrantTint")
            tint.set_editor_property("default_value",ue.LinearColor(1,1,1,1))
            blend=MAT.create_material_expression(m,ue.MaterialExpressionMultiply,-410,0)
            wire(lum,"",blend,"A");wire(tint,"",blend,"B")
            link(blend,"",ue.MaterialProperty.MP_BASE_COLOR)
        else:link(src,"RGB" if base else "",ue.MaterialProperty.MP_BASE_COLOR)
        if s.get("normal"):
            n=texture(m,images[s["normal"]],ue.MaterialSamplerType.SAMPLERTYPE_NORMAL,-410,-170)
            link(n,"RGB",ue.MaterialProperty.MP_NORMAL)
        if s.get("roughness_map"):
            r=texture(m,images[s["roughness_map"]],ue.MaterialSamplerType.SAMPLERTYPE_MASKS,-410,180)
            link(r,"R",ue.MaterialProperty.MP_ROUGHNESS)
        else:
            scalar(m,"roughness",s.get("roughness",.7))
        if s.get("role") in ("coat","silk","cloth"):
            finish_surface(m, .31 if s["role"]=="coat" else .22)
        scalar(m,"metallic",s.get("metallic",0.))
        finish_material(m);slots[name]=m
    return slots,spec,images

def fbx(filename,skeleton=None):
    ui=ue.FbxImportUI()
    ui.set_editor_property("automated_import_should_detect_type",False)
    ui.set_editor_property("mesh_type_to_import",ue.FBXImportType.FBXIT_ANIMATION if skeleton else ue.FBXImportType.FBXIT_SKELETAL_MESH)
    ui.set_editor_property("import_as_skeletal",True)
    ui.set_editor_property("import_mesh",skeleton is None)
    ui.set_editor_property("import_animations",skeleton is not None)
    ui.set_editor_property("import_materials",False)
    ui.set_editor_property("import_textures",False)
    ui.set_editor_property("create_physics_asset",False)
    if skeleton:ui.set_editor_property("skeleton",skeleton)
    data=ui.get_editor_property("anim_sequence_import_data" if skeleton else "skeletal_mesh_import_data")
    data.set_editor_property("convert_scene",True)
    data.set_editor_property("convert_scene_unit",True)
    if skeleton:
        data.set_editor_property("use_default_sample_rate",False)
        data.set_editor_property("custom_sample_rate",48)
    obj=imported(SRC/"RigLab"/(filename+".fbx"),"/Game/Characters/RigLab",ue.AnimSequence if skeleton else ue.SkeletalMesh,ui)
    return obj

def character_assets():
    slots,spec,_=character_materials()
    bind_materials=runpy.run_path(str(ROOT/"Scripts/rig_materials.py"))["bind_rig_materials"]
    assets={}
    data=ROOT/"Content/Data"
    cast=json.loads((data/"performances.json").read_text("utf-8-sig"))
    performances={row["number"]:row for row in cast}
    if len(performances)!=len(cast) or not set(performances).issubset(range(1,9)):
        raise ValueError("개그 출전자 번호가 중복되었거나 범위 밖입니다.")
    for name in ("Horse","Rider"):
        obj=fbx(name);assets[name]=obj
        bind_materials(obj,slots,spec)
        save(obj)
        sk=obj.get_editor_property("skeleton");save(sk)
        clips={name+"Idle":48,name+"Gallop":14}
        for row in cast:
            clip_name=row.get(name.lower())
            if clip_name:
                clips[clip_name]=row["frames24"]
        for clip,frames in clips.items():
            anim=fbx(clip,sk)
            if anim.get_editor_property("skeleton")!=sk or anim.get_play_length()<.1:raise RuntimeError(clip+" 스켈레톤/길이 오류")
            expected=frames/24
            if abs(anim.get_play_length()-expected)>1/48+.001:raise RuntimeError(clip+" 베이크한 클립의 길이가 변했습니다.")
            assets[clip]=anim
    profile=json.loads((SRC/"RigLab/profile.json").read_text("utf-8-sig"))
    for label,names in (("Horse",[profile["noseSocket"],profile["seatSocket"],*profile["hoofBones"]]),
                        ("Rider",[profile["headBone"],profile["eyeSocket"]])):
        probe=ue.SkeletalMeshComponent()
        probe.set_skinned_asset_and_update(assets[label])
        missing=[name for name in names if not probe.does_socket_exist(name)]
        if missing:raise RuntimeError(label+" 카메라/접지/결승 본 누락: "+", ".join(missing))

def build_park():
    ue.load_module("StaticMeshEditor")
    ue.load_module("LevelEditor")
    lod_editor=ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    # In an editor commandlet the tools module may have no subsystem instance.
    # SetLods operates on its mesh argument and uses no per-instance state.
    if lod_editor is None:
        lod_editor=ue.get_default_object(ue.StaticMeshEditorSubsystem)
    park_materials()
    src=SRC/"Stadium"
    layout=json.loads((src/"layout.json").read_text())
    names=set(layout)|{"GateLeaf","HoofClods"}
    sources={name:src/(name+".json") for name in names}
    props=SRC/"Props"
    for path in sorted(props.glob("*.mesh.json")):
        sources[path.name.removesuffix(".mesh.json")]=path
    for name in ("CarrotRod","CarrotCord","CarrotRoot"):
        sources[name]=props/(name+".json")
    prop_motion=ROOT/"Content/Data/prop_motion.json"
    staged=prop_motion.with_suffix(".new")
    staged.write_bytes((props/"prop_motion.json").read_bytes())
    os.replace(staged,prop_motion)
    meshes={}
    for name,path in sorted(sources.items()):
        obj=ue.StadiumWorkshop.import_park_mesh(str(path),"/Game/Environment/Geometry/"+name)
        if not obj:raise RuntimeError("경기장 메시 생성 실패 "+name)
        if name.startswith("Gallery") or name=="TerraceChair":
            reduction=ue.StaticMeshReductionOptions(False,[
                ue.StaticMeshReductionSettings(1.,1.),
                ue.StaticMeshReductionSettings(.48,.07),
                ue.StaticMeshReductionSettings(.18,.025)])
            if lod_editor.set_lods(obj,reduction)<1:
                raise RuntimeError("관람석 LOD 생성 실패 "+name)
        save(obj);meshes[name]=obj
    tools=ue.get_editor_subsystem(ue.EditorActorSubsystem)
    level=ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    if LIB.does_asset_exist(LEVEL):
        if not level.load_level(LEVEL):raise RuntimeError("기존 맵 열기 실패")
        for a in tools.get_all_level_actors():
            if "OddDerbyWorkshop" in [str(t) for t in a.tags]:
                if not tools.destroy_actor(a):raise RuntimeError("이전에 생성한 경기장 액터 갱신 실패")
    elif not level.new_level(LEVEL,False):raise RuntimeError("경기장 맵 생성 실패")
    def spawn(cls,loc=(0,0,0),rot=(0,0,0),label=None):
        a=tools.spawn_actor_from_class(cls,ue.Vector(*loc),ue.Rotator(roll=rot[2],pitch=rot[0],yaw=rot[1]))
        if not a:raise RuntimeError("액터 생성 실패 "+str(cls))
        a.set_editor_property("tags",["OddDerbyWorkshop"])
        if label:a.set_actor_label(label)
        return a
    park=spawn(ue.DerbyPark,label="SW Night Derby · 남측 관람석")
    for name,rows in layout.items():
        transforms=[]
        for x,y,z,yaw,sx,sy,sz in rows:
            tf=ue.Transform(location=ue.Vector(x*100,y*100,z*100),rotation=ue.Rotator(yaw=yaw),scale=ue.Vector(sx,sy,sz))
            transforms.append(tf)
        park.add_park_group(meshes[name],transforms)
    sun=spawn(ue.DirectionalLight,(0,0,2000),label="오후 일광")
    sky=imported(SRC/"Daylight/KloppenheimDay.hdr","/Game/Environment/Daylight",ue.TextureCube)
    cls=LIB.load_blueprint_class("/HDRIBackdrop/Blueprints/HDRIBackdrop")
    if not cls:raise RuntimeError("HDRIBackdrop 플러그인 클래스를 찾지 못했습니다.")
    backdrop=spawn(cls,(0,8000,-10),label="밝은 초원 원경")
    runpy.run_path(str(ROOT/"Scripts/park_daylight.py"))["apply_park_daylight"](sun,backdrop,sky)
    spawn(ue.PlayerStart,(-2000,-1200,170))
    for remaining in range(100,1200,100):
        # Kept identical to the wrapped oval in make_park.py.
        import sys
        if str(ROOT/"Scripts") not in sys.path:sys.path.insert(0,str(ROOT/"Scripts"))
        from make_park import track
        x,y,a=track(1200-remaining,-9.7)
        sign=spawn(ue.TextRenderActor,(x*100,y*100,245),(0,math.degrees(a)-90,0),f"{remaining} m")
        text=sign.get_component_by_class(ue.TextRenderComponent)
        text.set_text(str(remaining));text.set_world_size(42.)
        text.set_horizontal_alignment(ue.HorizTextAligment.EHTA_CENTER)
    if not level.save_current_level():raise RuntimeError("DerbyPark 맵 저장 실패")
    reports["map"]=LEVEL
    reports["park_instances"]=sum(map(len,layout.values()))

def main():
    if not reports["engine"].startswith("5.6."):raise RuntimeError("5.6.x용 워크숍입니다. 설치 버전: "+reports["engine"])
    character_assets()
    build_park()
    runpy.run_path(str(ROOT/"Scripts/import_event_field.py"),run_name="__main__")
    runpy.run_path(str(ROOT/"Scripts/import_festival_horses.py"),run_name="__main__")
    runpy.run_path(str(ROOT/"Scripts/import_duet_horse.py"),run_name="__main__")
    runpy.run_path(str(ROOT/"Scripts/import_encore.py"),run_name="__main__")
    runpy.run_path(str(ROOT/"Scripts/import_track_skins.py"),run_name="__main__")
    runpy.run_path(str(ROOT/"Scripts/make_event_catalog.py"),run_name="__main__")
    runpy.run_path(str(ROOT/"Scripts/bind_event_park.py"),run_name="__main__")
    runpy.run_path(str(ROOT/"Scripts/import_twin_jet.py"),run_name="__main__")
    runpy.run_path(str(ROOT/"Scripts/audio_import.py"),run_name="__main__")
    if not LIB.does_asset_exist(LEVEL):raise RuntimeError("저장한 맵 누락")
    reports["sound_waves"]=len([p for p in LIB.list_assets("/Game/Audio") if isinstance(LIB.load_asset(p),ue.SoundWave)])
    if reports["sound_waves"]!=39:raise RuntimeError("음악과 효과음 39개가 필요합니다.")
    reports["entrants"]=len(json.loads((ROOT/"Content/Data/rigs.json").read_text("utf-8"))["entrants"])
    if reports["entrants"]!=15:raise RuntimeError("출전 유형 열다섯 종이 필요합니다.")
    reports["ok"]=True
    reports["run_id"]=os.environ.get("ODD_DERBY_IMPORT_ID","interactive")

try:
    main()
except Exception:
    reports["ok"]=False;reports["error"]=traceback.format_exc()
    ue.log_error(reports["error"])
    raise
finally:
    (LOG/"import-report.json").write_text(json.dumps(reports,ensure_ascii=False,indent=2),encoding="utf8")

