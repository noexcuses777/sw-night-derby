"""Blender 3.3: render a motion audit using actual reimported FBX files.

blender -b -t 8 -P Scripts/review_fbx_motion.py -- <scratch folder> [--stills]
"""
import bpy
import json
import math
import sys
from pathlib import Path
from mathutils import Vector, kdtree
import numpy as np

ROOT=Path(__file__).resolve().parents[1]
RIG=ROOT/'ArtSource'/'RigLab'
args=sys.argv[sys.argv.index('--')+1:]
OUT=Path(args[0]).resolve()
OUT.mkdir(parents=True,exist_ok=True)
FRAMES=OUT/'frames'
FRAMES.mkdir(exist_ok=True)
STILLS='--stills' in args
test_meshes=('Tessalian_horse','Horse_mane_01','Horse_Tail','dude_head','m_tunic_short')


def verts(name):
    obj=bpy.data.objects[name].evaluated_get(bpy.context.evaluated_depsgraph_get())
    return [obj.matrix_world @ v.co for v in obj.data.vertices]


def sample_frame(f):
    scene=bpy.context.scene
    scene.frame_set(int(f),subframe=f-int(f))
    bpy.context.view_layer.update()


# Read the authored deformation first. Compare again after a new, empty scene
# imports the split delivery FBXs and attaches their actions to the base meshes.
bpy.ops.wm.open_mainfile(filepath=str(RIG/'RigLab.blend'))
reference={}
for f in (0,3,7,11):
    sample_frame(f)
    reference[f]={n:verts(n) for n in test_meshes}
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.render.fps=24


def load_fbx(name,clip=False):
    before=set(bpy.data.objects)
    acts=set(bpy.data.actions)
    bpy.ops.import_scene.fbx(filepath=str(RIG/(name+'.fbx')),use_image_search=True,anim_offset=1)
    new=set(bpy.data.objects)-before
    rig=next(o for o in new if o.type=='ARMATURE')
    if not clip:
        return rig
    action=next(iter(set(bpy.data.actions)-acts))
    action.use_fake_user=True
    action.name=name
    for o in new:
        bpy.data.objects.remove(o,do_unlink=True)
    return action


horse=load_fbx('Horse')
rider=load_fbx('Rider')
gallop=load_fbx('HorseGallop',True)
ride=load_fbx('RiderGallop',True)
celebrate=load_fbx('RiderCelebrate',True)
horse.animation_data_create().action=gallop
rider.animation_data_create().action=ride
errors={}
for f,mesh_set in reference.items():
    sample_frame(f+1)
    for name,positions in mesh_set.items():
        kd=kdtree.KDTree(len(positions))
        for idx,co in enumerate(positions):
            kd.insert(co,idx)
        kd.balance()
        dist=[kd.find(co)[2] for co in verts(name)]
        errors[name]=max(errors.get(name,0),max(dist))
print('FBX_WORLD_VERTEX_ERROR_METRES',errors,flush=True)
if max(errors.values())>.015:
    (OUT/'fbx-failure.json').write_text(json.dumps(errors,indent=2))
    raise RuntimeError('Clip/skin reimport exceeds 15 mm distance to reference mesh.')


def copy_runner(arm):
    duplicate=arm.copy()
    scene.collection.objects.link(duplicate)
    for child in arm.children:
        if child.type != 'MESH':
            continue
        obj=child.copy()
        scene.collection.objects.link(obj)
        obj.parent=duplicate
        for m in obj.modifiers:
            if m.type=='ARMATURE': m.object=duplicate
    return duplicate


# Measure the lower surface of each weighted hoof, not the pivot several
# centimetres above it. Each of these tracks is produced by the actual skin.
hooves=['Horse_Hoof_R','Horse_Hoof_L','Horse_Hoof_back_R','Horse_Hoof_back_L']
body=bpy.data.objects['Tessalian_horse']
groups={n:body.vertex_groups[n].index for n in hooves}
subsets={n:[v.index for v in body.data.vertices if any(g.group==idx and g.weight>=.5 for g in v.groups)] for n,idx in groups.items()}
tracks={n:[] for n in hooves}
for j in range(57):
    sample_frame(1+j*.25)
    points=np.asarray(verts('Tessalian_horse'))
    for n in hooves:
        foot=points[subsets[n]]
        bottom=foot[:,2].min()
        sole=foot[foot[:,2]<=bottom+.035].mean(axis=0)
        tracks[n].append([float(sole[0]),float(bottom)])
lowest=min(p[1] for tr in tracks.values() for p in tr)
slopes=[]
contact={}
for key,arr in tracks.items():
    p=np.asarray(arr)
    # Threshold is per foot, since each foot can reach a different lowest plane.
    threshold=p[:,1].min()+.04
    support=(p[:-1,1]<threshold)&(p[1:,1]<threshold)
    speeds=-np.diff(p[:,0])*96
    slopes+=speeds[support].tolist()
    contact[key]=dict(lowest_m=round(float(p[:,1].min()),4),
                      support_fraction=round(float(support.mean()),4),
                      contact_phase=round(float(np.argmin(p[:-1,1])/56),4))
speed=float(np.median(slopes))
stride=speed*14/24
metrics=dict(max_nearest_reference_error_m=errors,contact=contact,median_contact_speed_mps=speed,
             inferred_stride_m=stride,contact_speed_p10_p90=np.percentile(slopes,[10,90]).tolist(),
             ground_reference_m=lowest)
print('CONTACT_METRICS',metrics,flush=True)
speed=max(4,min(speed,15))
h2=copy_runner(horse)
r2=copy_runner(rider)


def nla(rig,action,end,offset=0,repeat=True):
    ad=rig.animation_data_create()
    ad.action=None
    while ad.nla_tracks:
        ad.nla_tracks.remove(ad.nla_tracks[0])
    strip=ad.nla_tracks.new().strips.new(action.name,1-offset,action)
    strip.action_frame_start=action.frame_range[0]
    strip.action_frame_end=action.frame_range[1]
    if repeat: strip.repeat=math.ceil((end+offset)/14)+1


nla(horse,gallop,98)
nla(rider,celebrate,98,repeat=False)
nla(h2,gallop,98,5)
nla(r2,ride,98,5)
# Separate travel paths, with a small relative approach to make the gesture readable.
def moving_root(label,mount,jockey,y,x0,v):
    obj=bpy.data.objects.new(label,None)
    scene.collection.objects.link(obj)
    mount.parent=obj
    jockey.parent=obj
    obj.location=(x0,y,-lowest)
    obj.keyframe_insert('location',frame=1)
    obj.location.x=x0+v*97/24
    obj.keyframe_insert('location',frame=98)
    for curve in obj.animation_data.action.fcurves:
        for key in curve.keyframe_points: key.interpolation='LINEAR'
    return obj


moving_root('Near athlete',horse,rider,-.55,0,speed)
moving_root('Outer athlete',h2,r2,1.45,-1.3,speed+.48)
for name,data in [('Near athlete',(horse,rider)),('Outer athlete',(h2,r2))]:
    for r in data:
        r.hide_render=False


def photo_ground(key):
    mat=bpy.data.materials.new(key)
    mat.use_nodes=True
    nt=mat.node_tree
    bs=nt.nodes.get('Principled BSDF')
    coord=nt.nodes.new('ShaderNodeTexCoord')
    map_node=nt.nodes.new('ShaderNodeMapping')
    map_node.inputs['Scale'].default_value=(.6,.6,.6)
    nt.links.new(coord.outputs['UV'],map_node.inputs['Vector'])
    for suffix,slot in [('diff','Base Color'),('rough','Roughness')]:
        tex=nt.nodes.new('ShaderNodeTexImage')
        tex.image=bpy.data.images.load(str(ROOT/'ArtSource'/'Ground'/f'{key}_{suffix}_2k.jpg'))
        if suffix=='rough': tex.image.colorspace_settings.name='Non-Color'
        nt.links.new(map_node.outputs['Vector'],tex.inputs['Vector'])
        nt.links.new(tex.outputs[0],bs.inputs[slot])
    normal=nt.nodes.new('ShaderNodeTexImage')
    normal.image=bpy.data.images.load(str(ROOT/'ArtSource'/'Ground'/f'{key}_nor_dx_2k.jpg'))
    normal.image.colorspace_settings.name='Non-Color'
    nt.links.new(map_node.outputs['Vector'],normal.inputs['Vector'])
    # The project ships DirectX normals. Blender expects the opposite green axis.
    sep=nt.nodes.new('ShaderNodeSeparateRGB')
    nt.links.new(normal.outputs[0],sep.inputs[0])
    inv=nt.nodes.new('ShaderNodeMath'); inv.operation='SUBTRACT'; inv.inputs[0].default_value=1
    nt.links.new(sep.outputs['G'],inv.inputs[1])
    rgb=nt.nodes.new('ShaderNodeCombineRGB')
    nt.links.new(sep.outputs['R'],rgb.inputs[0]); nt.links.new(inv.outputs[0],rgb.inputs[1])
    nt.links.new(sep.outputs['B'],rgb.inputs[2])
    bump=nt.nodes.new('ShaderNodeNormalMap'); bump.inputs['Strength'].default_value=.86
    nt.links.new(rgb.outputs[0],bump.inputs['Color']); nt.links.new(bump.outputs[0],bs.inputs['Normal'])
    return mat


def ground(name,half_x,min_y,max_y,z,mat):
    # Model coordinates drive UV density, so dimensions are real metres.
    verts=[(-half_x,min_y,z),(half_x,min_y,z),(half_x,max_y,z),(-half_x,max_y,z)]
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(verts,[],[(0,1,2,3)])
    layer=mesh.uv_layers.new(name='Metres')
    for item in mesh.loops: layer.data[item.index].uv=verts[item.vertex_index][:2]
    obj=bpy.data.objects.new(name,mesh)
    scene.collection.objects.link(obj)
    mesh.materials.append(mat)


ground('Turf',270,-230,230,-.012,photo_ground('leafy_grass'))
ground('Track',100,-7,4,0,photo_ground('raked_dirt'))
# Place a metre scale outside the horses' paths for assessing sliding.
ticks=bpy.data.materials.new('Ground survey paint')
ticks.diffuse_color=(.51,.45,.28,1)
tv=[]; tf=[]
for tick in range(-40,300):
    x=tick/4
    length=.25 if tick%4==0 else .12 if tick%2==0 else .06
    base=len(tv)
    tv.extend([(x,-1.60,.0015),(x+.023,-1.60,.0015),(x+.023,-1.60+length,.0015),(x,-1.60+length,.0015)])
    tf.append(tuple(range(base,base+4)))
scalemesh=bpy.data.meshes.new('Ground scale')
scalemesh.from_pydata(tv,[],tf)
scalemesh.materials.append(ticks)
scene.collection.objects.link(bpy.data.objects.new('Quarter-metre ticks',scalemesh))
palette=json.loads((ROOT/'ArtSource'/'Stadium'/'palette.json').read_text())
def track_fixture(name):
    src=json.loads((ROOT/'ArtSource'/'Stadium'/(name+'.json')).read_text())
    xyz=[]; faces=[]
    for slot,*points in src['faces']:
        first=len(xyz)
        xyz.extend([p[:3] for p in points])
        faces.append(tuple(range(first,len(xyz))))
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(xyz,[],faces)
    for slot in src['materials']:
        m=bpy.data.materials.new(slot)
        m.diffuse_color=(*palette[slot][:3],1)
        mesh.materials.append(m)
    for face,srcface in zip(mesh.polygons,src['faces']):
        face.material_index=srcface[0]
    return mesh


for name in ('RailBay','RailPost'):
    mesh=track_fixture(name)
    # Bay spans one metre in local X in project source.
    xmin=min(v.co.x for v in mesh.vertices)
    xmax=max(v.co.x for v in mesh.vertices)
    for step in range(-13,33):
        obj=bpy.data.objects.new(name,mesh)
        scene.collection.objects.link(obj)
        obj.location=(step*3,4.1,0)
        if name=='RailBay': obj.scale.x=3/(xmax-xmin)

scene.world=bpy.data.worlds.new('Daylight reference')
scene.world.use_nodes=True
nodes=scene.world.node_tree.nodes
env=nodes.new('ShaderNodeTexEnvironment')
env.image=bpy.data.images.load(str(ROOT/'ArtSource'/'Daylight'/'KloppenheimDay.hdr'))
scene.world.node_tree.links.new(env.outputs['Color'],nodes.get('Background').inputs['Color'])
nodes.get('Background').inputs['Strength'].default_value=.75
bpy.ops.object.light_add(type='SUN',location=(0,0,12))
sun=bpy.context.object
sun.data.energy=2.4; sun.data.angle=.08
sun.rotation_euler=(math.radians(23),math.radians(-25),math.radians(-24))
bpy.ops.object.camera_add(location=(1.35,-8.35,2.02))
cam=bpy.context.object
focus=Vector((.10,.35,1.22))
cam.rotation_euler=(focus-cam.location).to_track_quat('-Z','Y').to_euler()
cam.data.lens=54
cam.keyframe_insert('location',frame=1)
cam.location.x+=speed*97/24
cam.keyframe_insert('location',frame=98)
for curve in cam.animation_data.action.fcurves:
    for key in curve.keyframe_points: key.interpolation='LINEAR'
scene.camera=cam
scene.render.engine='CYCLES'
scene.cycles.samples=5
scene.cycles.use_denoising=True
scene.render.threads_mode='AUTO'
scene.render.resolution_x=768
scene.render.resolution_y=432
scene.render.resolution_percentage=100
scene.render.image_settings.file_format='PNG'
scene.render.use_persistent_data=True
scene.frame_start=1
scene.frame_end=98
pose_gaps=[]
for f in (1,8,25,44,60,75,96):
    sample_frame(f)
    hip=rider.matrix_world@rider.pose.bones['hip'].head
    seat=horse.matrix_world@horse.pose.bones['prop_saddle'].head
    pose_gaps.append([f,round(hip.z-seat.z,4)])
metrics['hip_minus_saddle_pivot_m']=pose_gaps
metrics['video_seconds']=98/24
(OUT/'motion.json').write_text(json.dumps(metrics,indent=2),encoding='utf-8')
for f in ([1,8,25,44,60,75,96] if STILLS else range(1,99)):
    sample_frame(f)
    scene.render.filepath=str(FRAMES/f'{f:04}.png')
    bpy.ops.render.render(write_still=True)
print('REVIEW_RENDERED',OUT,flush=True)
