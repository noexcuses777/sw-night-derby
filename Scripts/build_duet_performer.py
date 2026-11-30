"""Export the split horse's two real performers from the editable licensed rider rig.
Run with Blender 3.3+ in background mode. Only the jersey, boots, face and helmet
are used. Each action is keyed in metres with the floor at zero and no root motion.
"""
from pathlib import Path
import json, math, sys
import bpy
import numpy as np
from mathutils import Matrix, Vector

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'Scripts'))
from build_rider_gags import Pose
from duet_fall import make_fall, sole_vertex_offsets
out=root/'ArtSource/DuetHorse';out.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=str(root/'ArtSource/RigLab/RigLab.blend'))
rig=bpy.data.objects['RiderRig']
parts=[bpy.data.objects[n] for n in ('m_tunic_short','dude_head','HelmetSilk','HelmetPeak')]
rig.animation_data_clear();rig.animation_data_create()
rig.name='CostumeRunnerRig'
scene=bpy.context.scene;scene.render.fps=30
bones=list(rig.pose.bones)
rests={b.name:b.bone.matrix_local.copy() for b in bones}
family={b.name:[b.name]+[c.name for c in b.children_recursive] for b in bones}
weights={}
clouds=sole_vertex_offsets(parts[0],rests)
for obj in parts:
    vv=np.array([(*v.co,1.) for v in obj.data.vertices]); ws=np.zeros((len(vv),len(bones)))
    for v in obj.data.vertices:
        for group in v.groups:
            n=obj.vertex_groups[group.group].name
            if n in rests:ws[v.index,bones.index(rig.pose.bones[n])]=group.weight
    ws/=np.maximum(ws.sum(1,keepdims=True),.00001)
    weights[obj.name]=[(b.name,np.flatnonzero(ws[:,i]),vv[ws[:,i]>0]*ws[ws[:,i]>0,i,None]) for i,b in enumerate(bones) if ws[:,i].any()]

def bounds(p):
    cloud=[]
    for o in parts:
        a=np.zeros((len(o.data.vertices),3))
        for name,idx,v in weights[o.name]:a[idx]+=v@np.array(p.mats[name]@rests[name].inverted()).T[:,:3]
        cloud.append(a)
    v=np.concatenate(cloud);return v.min(0),v.max(0)

def smooth(a,b,t):
    u=max(0.,min(1.,(t-a)/(b-a)));return u*u*(3.-2.*u)

def shift(p,d):
    transform=Matrix.Translation(Vector(d))
    for key in family['hip']:p.mats[key]=transform@p.mats[key]

def make_pose(clip,u):
    p=Pose(rests,family);run=clip=='DuetSprint';fall='Fall' in clip
    if fall:
        return make_fall(p,rests,clouds,shift,u,clip=='DuetRearFall')
    if run: bob=.037*math.cos(2*math.tau*u+.8)
    else:bob=.012*math.sin(math.tau*u)
    hipZ=.90+bob
    shift(p,Vector((-.015,0.,hipZ))-p.loc('hip'))
    p.turn('spine',.14,'Y');p.turn('chest',.06,'Y')
    p.turn('neck',-.16,'Y')
    p.turn('head',.09*math.sin(math.pi*u) if not run else -.04*math.sin(math.tau*u),'Z')
    for side,sgn in [('L',1),('R',-1)]:
        phase=(u+(.5 if sgn==1 else 0.))%1
        stance=.23; v=min(1,max(0,(phase-stance)/(1-stance)));swing=math.sin(math.pi*v)**2
        stride=3.28*(.5*stance-phase+v*v*(3-2*v))
        x=stride if run else .13*sgn
        z=.067+(.30*swing if run else 0.)
        toe=Vector((x,.115*sgn,z));thigh,shin,foot=('thigh_'+side,'leg_'+side,'foot_'+side)
        p.reach((thigh,shin,foot),toe,Vector((1.,sgn*.10,0.)),rests[foot]);p.turn(foot,-.23*math.sin(math.tau*v)*swing if run else 0.,'Y')
        grip=Vector((.035,sgn*.286,1.13+bob))
        p.reach(('arm_'+side,'forearm_'+side,'hand_'+side),grip,Vector((-.65,sgn*.85,-.08)))
    low,high=bounds(p)
    # A person on their side supports themselves on the ground. In the running
    # clip, preserve a few centimetres of suspension between planted steps.
    airborne=.026*max(0,-math.cos(2*math.tau*u-.5))**2 if run else 0.
    shift(p,(0,0,.003+airborne-low[2]));return p

bpy.ops.object.select_all(action='DESELECT');rig.select_set(True)
for o in parts:o.select_set(True)
bpy.context.view_layer.objects.active=rig
common=dict(use_selection=True,axis_forward='-Y',axis_up='Z',apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',add_leaf_bones=False,bake_anim_use_all_actions=False,bake_anim_use_nla_strips=False,bake_anim_step=1,bake_anim_simplify_factor=0,path_mode='RELATIVE')
for b in bones:b.matrix_basis=Matrix.Identity(4)
falls_only='--falls-only' in sys.argv
if not falls_only:bpy.ops.export_scene.fbx(filepath=str(out/'DuetRunner.fbx'),bake_anim=False,**common)
report=json.loads((out/'poses.json').read_text('utf8')) if falls_only else {}
for name,frames in [('DuetWait',48),('DuetSprint',24),('DuetFrontFall',204),('DuetRearFall',204)]:
    if falls_only and 'Fall' not in name:continue
    action=bpy.data.actions.new(name);rig.animation_data.action=action;curves={};prev={};range_=[]
    for i in range(frames+1):
        p=make_pose(name,i/frames);bb=bounds(p);range_.append([round(float(bb[0][2]),4),round(float(bb[1][2]),4)])
        for b in bones:
            if b.name not in family['hip']:continue
            local=rests[b.name].inverted_safe()
            if b.parent:local=local@rests[b.parent.name]@p.mats[b.parent.name].inverted_safe()
            loc,q,scale=(local@p.mats[b.name]).decompose()
            if b.name in prev:q.make_compatible(prev[b.name])
            prev[b.name]=q.copy()
            for prop,vals in [('location',loc),('rotation_quaternion',q)]:
                for k,value in enumerate(vals):curves.setdefault((b.name,prop,k),[]).extend([i,value])
    for (bn,prop,k),v in curves.items():
        c=action.fcurves.new(f'pose.bones["{bn}"].{prop}',index=k,action_group=bn);c.keyframe_points.add(len(v)//2);c.keyframe_points.foreach_set('co',v)
        for key in c.keyframe_points:key.interpolation='LINEAR'
        c.update()
    scene.frame_start=0;scene.frame_end=frames;scene.frame_set(0)
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),bake_anim=True,**common)
    report[name]=dict(frames=frames+1,groundMinM=min(x[0] for x in range_),helmetMaxM=max(x[1] for x in range_),lowestPoseHeightM=min(x[1] for x in range_))
(out/'poses.json').write_text(json.dumps(report,indent=2)+'\n','utf8');print('DUET_RUNNER',report,flush=True)
