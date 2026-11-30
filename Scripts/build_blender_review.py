"""Create an editable Blender-only stadium art review from the runtime's mesh sources."""
import json
import math
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector

root=Path(__file__).resolve().parents[1]
art=root/'ArtSource'
stage=art/'Stadium'
renders=root/'Docs/ArtReview'
renders.mkdir(exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version=0
sc=bpy.context.scene
sc.name='SW Night Derby · Blender asset review'
sc.render.engine='CYCLES'
sc.cycles.samples=18
sc.cycles.use_denoising=True
sc.cycles.max_bounces=5
sc.render.resolution_x=1920;sc.render.resolution_y=1080
sc.render.resolution_percentage=100
sc.render.fps=24
sc.frame_start=0;sc.frame_end=444
sc.unit_settings.system='METRIC'
sc.view_settings.view_transform='Filmic'
sc.view_settings.look='Medium High Contrast'
sc.view_settings.exposure=.28
world=bpy.data.worlds.new('Kloppenheim daylight')
sc.world=world;world.use_nodes=True
world_cycles=world.cycles;world_cycles.sampling_method='AUTOMATIC'
env=world.node_tree.nodes.new('ShaderNodeTexEnvironment')
env.image=bpy.data.images.load(str(art/'Daylight/KloppenheimDay.hdr'))
bg=world.node_tree.nodes.get('Background')
bg.inputs['Strength'].default_value=.90
world.node_tree.links.new(env.outputs[0],bg.inputs[0])
pitch=math.radians(-38);yaw=math.radians(-34)
sunbeam=Vector((math.cos(pitch)*math.cos(yaw),math.cos(pitch)*math.sin(yaw),math.sin(pitch)))
# Rotate the spherical panorama so its brightest sky patch agrees with the directional key.
iw,ih=env.image.size
px=np.empty(iw*ih*4,dtype='f4');env.image.pixels.foreach_get(px)
luma=px.reshape((ih,iw,4))[:,:,:3].sum(axis=2)
py,px_idx=np.unravel_index(luma.argmax(),luma.shape)
az=(.5-(px_idx+.5)/iw)*math.tau; el=((py+.5)/ih-.5)*math.pi
captured=Vector((math.cos(az)*math.cos(el),math.sin(az)*math.cos(el),math.sin(el)))
rot=world.node_tree.nodes.new('ShaderNodeVectorRotate')
rot.rotation_type='Z_AXIS'
desired=-sunbeam
rot.inputs['Angle'].default_value=math.atan2(captured.y,captured.x)-math.atan2(desired.y,desired.x)
coords=world.node_tree.nodes.new('ShaderNodeTexCoord')
world.node_tree.links.new(coords.outputs['Generated'],rot.inputs['Vector'])
world.node_tree.links.new(rot.outputs['Vector'],env.inputs['Vector'])
del px,luma
sun=bpy.data.lights.new('Afternoon sun','SUN')
sun.energy=2.15;sun.color=(1,.948,.855);sun.angle=math.radians(2.5)
light=bpy.data.objects.new('Solar direction −38°, −34°',sun);sc.collection.objects.link(light)
light.rotation_euler=sunbeam.to_track_quat('-Z','Y').to_euler()


def tex(mat,path,srgb=True):
    t=mat.node_tree.nodes.new('ShaderNodeTexImage')
    t.image=bpy.data.images.load(str(path),check_existing=True)
    if not srgb:t.image.colorspace_settings.name='Non-Color'
    return t


def park_material(name,params):
    mat=bpy.data.materials.new(name)
    mat.use_nodes=True
    bs=mat.node_tree.nodes.get('Principled BSDF');link=mat.node_tree.links.new
    bs.inputs['Base Color'].default_value=(*params[:3],1)
    bs.inputs['Roughness'].default_value=params[3];bs.inputs['Metallic'].default_value=params[4]
    if name in ('Clay','Turf','Lawn','LawnLight'):
        key={'Clay':'raked_dirt','Turf':'leafy_grass','Lawn':'field_lawn','LawnLight':'field_lawn'}[name]
        def ground(kind,srgb=False):return tex(mat,art/'Ground'/(key+'_'+kind+'_2k.jpg'),srgb)
        base=ground('diff',True).outputs[0]
        if name=='Clay':
            wear=tex(mat,art/'Ground/TrackWear.png',False)
            coord=mat.node_tree.nodes.new('ShaderNodeTexCoord')
            mapping=mat.node_tree.nodes.new('ShaderNodeMapping')
            mapping.vector_type='POINT'
            mapping.inputs['Scale'].default_value=(1/24,1/9,1)
            # Source vertices use top-origin V, while the Blender material uses bottom-origin V.
            mapping.inputs['Location'].default_value=(0,1-1/9,0)
            link(coord.outputs['UV'],mapping.inputs['Vector']);link(mapping.outputs['Vector'],wear.inputs['Vector'])
            grade=mat.node_tree.nodes.new('ShaderNodeMixRGB');grade.blend_type='MULTIPLY';grade.inputs[0].default_value=1
            grade.inputs[2].default_value=(.70,.58,.49,1);link(base,grade.inputs[1])
            dirt=mat.node_tree.nodes.new('ShaderNodeMixRGB');dirt.blend_type='MULTIPLY';dirt.inputs[0].default_value=1
            link(grade.outputs[0],dirt.inputs[1]);link(wear.outputs[0],dirt.inputs[2]);base=dirt.outputs[0]
        else:
            grade=mat.node_tree.nodes.new('ShaderNodeMixRGB');grade.blend_type='MULTIPLY'
            grade.inputs['Fac'].default_value=1
            tint={'Turf':(.57,.91,.65),'Lawn':(.72,.89,.70),'LawnLight':(.80,.97,.79)}[name]
            grade.inputs['Color2'].default_value=(*tint,1);link(base,grade.inputs['Color1'])
            base=grade.outputs[0]
        link(base,bs.inputs['Base Color'])
        link(ground('rough').outputs[0],bs.inputs['Roughness'])
        normal=ground('nor_dx')
        split=mat.node_tree.nodes.new('ShaderNodeSeparateRGB');link(normal.outputs[0],split.inputs[0])
        green=mat.node_tree.nodes.new('ShaderNodeMath');green.operation='SUBTRACT'
        green.inputs[0].default_value=1;link(split.outputs['G'],green.inputs[1])
        packed=mat.node_tree.nodes.new('ShaderNodeCombineRGB')
        link(split.outputs['R'],packed.inputs['R']);link(green.outputs[0],packed.inputs['G']);link(split.outputs['B'],packed.inputs['B'])
        nm=mat.node_tree.nodes.new('ShaderNodeNormalMap');link(packed.outputs[0],nm.inputs['Color'])
        link(nm.outputs[0],bs.inputs['Normal'])
    if name.startswith('Plant_'):
        photo=tex(mat,art/'Planting'/(name+'.png'))
        link(photo.outputs['Color'],bs.inputs['Base Color'])
        link(photo.outputs['Alpha'],bs.inputs['Alpha']);mat.blend_method='CLIP'
    return mat


def instantiate_park():
    layout=json.loads((stage/'layout.json').read_text())
    mats={k:park_material(k,v) for k,v in json.loads((stage/'palette.json').read_text()).items()}
    for name,rows in layout.items():
        body=json.loads((stage/(name+'.json')).read_text())
        verts=[];faces=[];uv=[];indices=[];lookup={}
        for face in body['faces']:
            poly=[]
            for x,y,z,u,v in face[1:]:
                p=(x,y,z)
                if p not in lookup:lookup[p]=len(verts);verts.append(p)
                poly.append(lookup[p]);uv.append((u,1-v))
            faces.append(poly);indices.append(face[0])
        mesh=bpy.data.meshes.new(name);mesh.from_pydata(verts,[],faces);mesh.update()
        for slot in body['materials']:mesh.materials.append(mats[slot])
        mesh.polygons.foreach_set('material_index',indices)
        layer=mesh.uv_layers.new(name='UVMap')
        layer.data.foreach_set('uv',np.asarray(uv,dtype='f4').ravel())
        coll=bpy.data.collections.new(name+' instances');sc.collection.children.link(coll)
        for j,(x,y,z,angle,sx,sy,sz) in enumerate(rows):
            obj=bpy.data.objects.new(f'{name} {j+1:03}',mesh)
            coll.objects.link(obj);obj.location=(x,y,z);obj.rotation_euler.z=math.radians(angle);obj.scale=(sx,sy,sz)
    return sum(map(len,layout.values()))


def load_entrant(num):
    # Append each armature and its skinned meshes, then assign distinct coat/jersey surfaces.
    # Blender automatically remaps the original per-mesh armature modifiers.
    with bpy.data.libraries.load(str(art/'RigLab/RigLab.blend'),link=False) as (available,load):
        load.objects=list(available.objects)
        load.actions=list(available.actions)
    coll=bpy.data.collections.new(f'{num:02d} · entrant');sc.collection.children.link(coll)
    form=bpy.data.objects.new(f'Runner {num:02d}',None);coll.objects.link(form)
    actions={a.name.split('.')[0]:a for a in load.actions if a}
    for obj in load.objects:
        if obj is None:continue
        coll.objects.link(obj)
        if obj.type=='ARMATURE':
            obj.parent=form
            animal=obj.name.startswith('Horse')
            clip=actions[('Horse' if animal else 'Rider')+'Gallop']
            obj.animation_data_clear();ad=obj.animation_data_create()
            tr=ad.nla_tracks.new();strip=tr.strips.new('Gallop',0,clip)
            strip.scale=4.05/(16.0*(14/24))
            strip.repeat=100
            if num==8:strip.frame_start-=1.8
        if num==8 and obj.type=='MESH':
            for slot in obj.material_slots:
                if not slot.material:continue
                n=slot.material.name.split('.')[0]
                if n not in ('horse_brown','Silks'):continue
                if n=='horse_brown':
                    replacement=slot.material.copy();replacement.name='Entrant 08 dark chestnut'
                    t=next(t for t in replacement.node_tree.nodes if t.type=='TEX_IMAGE' and t.image and 'horse_brown' in t.image.name)
                    t.image=bpy.data.images.load(str(art/'RigLab/Textures/horse_dark_chestnut.png'),check_existing=True)
                else:
                    replacement=bpy.data.materials.get('Entrant 08 burgundy')
                    if replacement is None:
                        replacement=slot.material.copy();replacement.name='Entrant 08 burgundy'
                        bs=replacement.node_tree.nodes.get('Principled BSDF')
                        for l in list(bs.inputs['Base Color'].links):replacement.node_tree.links.remove(l)
                        bs.inputs['Base Color'].default_value=(.20,.025,.041,1)
                slot.material=replacement
    start_x=-151
    marks=[(0,0),(120,80),(240,160),(360,240),(444,295.119)]
    for fr,travel in marks:
        # The preview records the same lead change endpoints as the rehearsal. Motion between
        # marks is interpolated independently of the executable's deterministic race timeline.
        separation=np.interp(fr/24,[0,13.4167,16.9889,18.5],[-1.3,-1.666,1.8509,2.05])
        form.location=(start_x+travel+(separation if num==8 else 0),-1.45 if num==1 else 1.3,.016)
        form.keyframe_insert('location',frame=fr)
    for curve in form.animation_data.action.fcurves:
        for pt in curve.keyframe_points:pt.interpolation='LINEAR'
    rider=next(o for o in coll.objects if o.type=='ARMATURE' and o.name.startswith('Rider'))
    return form,rider


def camera(name,runner,offset,look,lens):
    data=bpy.data.cameras.new(name);data.lens=lens;data.clip_end=2400
    obj=bpy.data.objects.new(name,data);sc.collection.objects.link(obj);obj.parent=runner
    obj.location=offset;obj.rotation_euler=(Vector(look)-Vector(offset)).to_track_quat('-Z','Y').to_euler()
    return obj


count=instantiate_park()
home,jockey=load_entrant(1)
away,other=load_entrant(8)
side=camera('Broadcast',home,(3.0,10.3,1.62),(-.3,1.1,1.30),39)
chase=camera('Low pursuit',home,(-5.8,-2.8,1.50),(.25,.50,1.23),29)
eye=camera('Rider eye',home,(0,0,0),(10,0,-2.35),16)
eye.data.clip_start=.045
eye_anchor=eye.constraints.new('COPY_LOCATION')
eye_anchor.target=jockey;eye_anchor.subtarget='CameraEye'
for obj in jockey.children:
    if obj.name.split('.')[0] in ('dude_head','HelmetSilk','HelmetPeak'):
        for frame,hidden in ((0,False),(369,False),(370,True),(444,True)):
            obj.hide_render=hidden;obj.keyframe_insert('hide_render',frame=frame)
            obj.hide_viewport=hidden;obj.keyframe_insert('hide_viewport',frame=frame)
sc.camera=side
for f,cam in ((0,side),(217,chase),(370,eye)):
    m=sc.timeline_markers.new(cam.name,frame=f);m.camera=cam
sc.frame_set(180)
for img in bpy.data.images:
    if img.filepath and not img.packed_file:
        p=Path(bpy.path.abspath(img.filepath))
        if not p.exists():
            p=art/'RigLab/Textures'/Path(img.filepath).name
        if p.is_file():img.filepath=str(p)
for screen in bpy.data.screens:
    for area in screen.areas:
        if area.type=='VIEW_3D':area.spaces.active.region_3d.view_perspective='CAMERA'
target=art/'StadiumReview.blend'
bpy.ops.wm.save_as_mainfile(filepath=str(target),compress=True)
bpy.ops.file.make_paths_relative()
bpy.ops.wm.save_as_mainfile(filepath=str(target),compress=True)
print('PARK_REVIEW',count,flush=True)
for fr,cam,file in ((180,side,'Blender_Broadcast'),(255,chase,'Blender_Pursuit'),(423,eye,'Blender_RiderEye')):
    if '--eye-only' in sys.argv and cam!=eye:continue
    sc.frame_set(fr);sc.camera=cam
    sc.render.filepath=str(renders/(file+'.png'))
    bpy.ops.render.render(write_still=True)
