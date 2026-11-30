"""Import, bind and validate the two-person performance inside UE 5.6."""
from pathlib import Path
import json,sys
import unreal as u
root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
sys.path.insert(0,str(root/"Scripts"))
from import_event_field import import_one,save
from rig_materials import bind_rig_materials

def install():
    src=root/"ArtSource/DuetHorse";dest="/Game/Characters/DuetHorse"
    spec=json.loads((root/"ArtSource/RigLab/materials.json").read_text("utf-8-sig"))
    materials={n:u.EditorAssetLibrary.load_asset("/Game/Characters/RigLab/Materials/M_Rig_"+format(i,"02d")) for i,n in enumerate(spec)}
    mesh=import_one(src/"DuetRunner.fbx",dest,u.SkeletalMesh)
    bind_rig_materials(mesh,materials,spec);save(mesh)
    skel=mesh.get_editor_property("skeleton");save(skel)
    probe=u.SkeletalMeshComponent();probe.set_skinned_asset_and_update(mesh)
    for joint in ("head","hip","foot_L","foot_R","hand_L","hand_R"):
        if not probe.does_socket_exist(joint):raise RuntimeError((mesh.get_name(),joint))
    clips={}
    for name in ("DuetWait","DuetSprint","DuetFrontFall","DuetRearFall"):
        clip=import_one(src/(name+".fbx"),dest,u.AnimSequence,skel,sample_rate=30);save(clip)
        if clip.get_editor_property("skeleton")!=skel or clip.get_play_length()<.5:raise RuntimeError(name)
        clips[name]=clip.get_play_length()
    install_shells()
    (root/"Saved/Workshop").mkdir(parents=True,exist_ok=True)
    (root/"Saved/Workshop/duet-horse.json").write_text(json.dumps(clips,indent=2)+"\n","utf8")
    u.log("DUET_HORSE_IMPORTED "+str(clips))

def install_shells():
    src=root/"ArtSource/DuetHorse";dest="/Game/Characters/DuetHorse"
    library=u.EditorAssetLibrary
    spec=json.loads((root/"ArtSource/RigLab/materials.json").read_text("utf-8-sig"))
    originals={n:library.load_asset("/Game/Characters/RigLab/Materials/M_Rig_"+format(i,"02d")) for i,n in enumerate(spec)}
    binding={"GallerySilver":"DerbyIris","GallerySkinC":"DerbyLid","GalleryHair":"hair_brown",
             "GallerySkinA":"hele_a","GalleryBlue":"Silks","ClubSaffron":"SilkGold","ClubCream":"Breeches",
             "GalleryShoe":"BootLeather","GalleryDenim":"Glove","GallerySlate":"Peak"}
    for name in ("DuetFront","DuetRear","DuetPilot","DuetPilotHead","DuetRein"):
        mesh=u.StadiumWorkshop.import_park_mesh(str(src/(name+".json")),dest+"/"+name)
        if not mesh or mesh.get_bounds().box_extent.x<(8 if name.startswith("DuetPilot") else 40):raise RuntimeError(name)
        for i,slot in enumerate(mesh.get_editor_property("static_materials")):
            key=str(slot.get_editor_property("material_slot_name"))
            if key in binding:
                mat=originals[binding[key]]
                if not mat:raise RuntimeError((name,key))
                mesh.set_material(i,mat)
                if mesh.get_material(i)!=mat:raise RuntimeError((name,key,"bind"))
        save(mesh)
    from import_duet_paper import install_paper
    install_paper()

if __name__ in ("__main__","builtins"):install()
