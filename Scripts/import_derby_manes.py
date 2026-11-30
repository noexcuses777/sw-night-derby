"""Import the sculpted regent forelocks, their continuous UV and four authored surface maps."""
from pathlib import Path
import unreal as u


def apply_manes():
    base=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'ArtSource/EventField'
    folder='/Game/Environment/EventField'
    tex_folder=folder+'/Tack'
    library=u.EditorAssetLibrary
    tools=u.AssetToolsHelpers.get_asset_tools()
    ml=u.MaterialEditingLibrary
    images={}
    for name in ('BlackFiber','HoneyFiber','FiberNormal','FiberRoughness'):
        t=u.AssetImportTask()
        t.filename=str(base/'Tack'/(name+'.png'));t.destination_path=tex_folder
        t.destination_name=name;t.automated=True;t.replace_existing=True;t.save=False
        tools.import_asset_tasks([t])
        image=next(o for o in t.get_objects() if isinstance(o,u.Texture2D))
        if name=='FiberNormal':
            image.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_NORMALMAP)
        elif name=='FiberRoughness':
            image.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_MASKS)
        image.set_editor_property('srgb',name in ('BlackFiber','HoneyFiber'))
        if not library.save_loaded_asset(image,False):raise RuntimeError(name)
        images[name]=image
    for name,color in [('RegentMane','BlackFiber'),('GoldRegent','HoneyFiber')]:
        matname='M_'+name
        mat=library.load_asset(tex_folder+'/'+matname) if library.does_asset_exist(tex_folder+'/'+matname) else tools.create_asset(matname,tex_folder,u.Material,u.MaterialFactoryNew())
        ml.delete_all_material_expressions(mat)
        for y,texture,pin,param,kind in [
                (0,color,'RGB',u.MaterialProperty.MP_BASE_COLOR,u.MaterialSamplerType.SAMPLERTYPE_COLOR),
                (190,'FiberNormal','RGB',u.MaterialProperty.MP_NORMAL,u.MaterialSamplerType.SAMPLERTYPE_NORMAL),
                (380,'FiberRoughness','R',u.MaterialProperty.MP_ROUGHNESS,u.MaterialSamplerType.SAMPLERTYPE_MASKS)]:
            node=ml.create_material_expression(mat,u.MaterialExpressionTextureSample,-440,y)
            node.set_editor_property('texture',images[texture]);node.set_editor_property('sampler_type',kind)
            if not ml.connect_material_property(node,pin,param):raise RuntimeError((name,texture))
        ml.recompile_material(mat)
        if not library.save_loaded_asset(mat,False):raise RuntimeError(matname)
        mesh=u.StadiumWorkshop.import_park_mesh(str(base/'Geometry'/(name+'.json')),folder+'/'+name)
        if not mesh:raise RuntimeError(name)
        mesh.set_material(0,mat)
        if not library.save_loaded_asset(mesh,False) or mesh.get_material(0)!=mat:raise RuntimeError(name)
    u.log('DERBY_EQUINE_MANE_SURFACES_OK')


if __name__ in ('__main__','builtins'):
    apply_manes()
