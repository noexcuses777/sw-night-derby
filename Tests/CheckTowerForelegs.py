"""Check every forelimb chain against the source horse on reimported Tower gait clips."""
import json,sys
from pathlib import Path
import bpy,numpy as np
p=Path(__file__).resolve().parents[1]
names=[f'Horse_{n}_{lr}' for lr in ('L','R') for n in ('shoulder','upperarm','Arm','Forearm','Hand','Hoof')]
def read(rel):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(p/'ArtSource'/rel))
    r=next(o for o in bpy.data.objects if o.type=='ARMATURE')
    sc=bpy.context.scene;start,end=r.animation_data.action.frame_range
    traj=[]
    for i in range(97):
        k=start+(end-start)*i/96;sc.frame_set(int(k),subframe=k-int(k))
        traj.append([tuple(r.matrix_world@r.pose.bones[n].head*100) for n in names])
    return np.asarray(traj)
report={}
reference={}
for clip in ('Idle','Gallop'):
    before=read('RigLab/Horse'+clip+'.fbx');after=read('FestivalHorses/Tower'+clip+'.fbx')
    reference[clip]=before.tolist()
    d=np.linalg.norm(after-before,axis=-1)
    report[clip]=dict(phases=97,joints=names,maximumPositionDifferenceCm=float(d.max()),minimumLeftHoofJointCm=float(after[:,5,2].min()),minimumRightHoofJointCm=float(after[:,11,2].min()))
    if d.max()>.45:raise ValueError(report[clip])
folder=p/'Docs/SWNight16';folder.mkdir(exist_ok=True)
(folder/'TowerForelegs.json').write_text(json.dumps(report,indent=2),encoding='utf8')
cache=p/'Saved/Workshop/tower-gait-reference.json'
cache.parent.mkdir(parents=True,exist_ok=True)
cache.write_text(json.dumps(reference),'utf8')
print('SW16_FORELEGS',report)
