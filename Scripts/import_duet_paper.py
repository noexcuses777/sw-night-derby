"""Bind the kraft maps to the painted faces and the inside of both hollow props."""
from pathlib import Path
import sys,json
import unreal as u
root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
sys.path.insert(0,str(root/"Scripts"))
from import_event_field import import_one,save
def install_paper():
    dest="/Game/Characters/DuetHorse";folder=dest+"/Paper";src=root/"ArtSource/DuetHorse/Paper"
    lib=u.EditorAssetLibrary;edit=u.MaterialEditingLibrary;assets=u.AssetToolsHelpers.get_asset_tools()
    images={}
    for label in ("HoneyKraft","UmberKraft","RawLiner","PulpNormal","PulpRoughness"):
        texture=import_one(src/(label+".png"),folder,u.Texture2D)
        if label=="PulpNormal":texture.set_editor_property("compression_settings",u.TextureCompressionSettings.TC_NORMALMAP)
        if label=="PulpRoughness":texture.set_editor_property("compression_settings",u.TextureCompressionSettings.TC_MASKS)
        texture.set_editor_property("srgb",label not in ("PulpNormal","PulpRoughness"));save(texture)
        images[label]=texture
    materials={}
    for slot,base in (("GalleryOchre","HoneyKraft"),("GalleryBrown","UmberKraft"),("Canvas","RawLiner")):
        name="M_"+base;p=folder+"/"+name
        mat=lib.load_asset(p) if lib.does_asset_exist(p) else assets.create_asset(name,folder,u.Material,u.MaterialFactoryNew())
        edit.delete_all_material_expressions(mat)
        for i,(texture,pin,prop,sampler) in enumerate([
            (base,"RGB",u.MaterialProperty.MP_BASE_COLOR,u.MaterialSamplerType.SAMPLERTYPE_COLOR),
            ("PulpNormal","RGB",u.MaterialProperty.MP_NORMAL,u.MaterialSamplerType.SAMPLERTYPE_NORMAL),
            ("PulpRoughness","R",u.MaterialProperty.MP_ROUGHNESS,u.MaterialSamplerType.SAMPLERTYPE_MASKS)]):
            node=edit.create_material_expression(mat,u.MaterialExpressionTextureSample,-390,i*190)
            node.set_editor_property("texture",images[texture]);node.set_editor_property("sampler_type",sampler)
            if not edit.connect_material_property(node,pin,prop):raise RuntimeError((base,texture))
        edit.recompile_material(mat);save(mat);materials[slot]=mat
    bound={}
    for name in ("DuetFront","DuetRear"):
        mesh=lib.load_asset(dest+"/"+name);slots=mesh.get_editor_property("static_materials");bound[name]=[]
        for i,s in enumerate(slots):
            label=str(s.get_editor_property("material_slot_name"))
            if label in materials:
                mesh.set_material(i,materials[label]);bound[name].append(label)
                if mesh.get_material(i)!=materials[label]:raise RuntimeError((name,label))
        if set(bound[name])!=set(materials):raise RuntimeError((name,bound[name]))
        save(mesh)
    (root/"Saved/Workshop/duet-paper.json").write_text(json.dumps(bound,indent=2)+"\n","utf8")
    u.log("DUET_PAPER_BOUND")
if __name__ in ("__main__","builtins"):install_paper()
