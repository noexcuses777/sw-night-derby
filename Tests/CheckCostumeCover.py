"""Independently refit the idle and sprint FBXs into the assembled external costume."""
from pathlib import Path
import ast
import json
import math

import bpy
import numpy as np

root=Path(__file__).resolve().parents[1]
art=root/'ArtSource/DuetHorse'
source=ast.parse((root/'Scripts/make_duet_shells.py').read_text('utf8'))
profile=np.array(next(ast.literal_eval(n.value) for n in source.body
                      if isinstance(n,ast.Assign) and getattr(n.targets[0],'id',None)=='profile'))
report={}
for clip in ('DuetWait','DuetSprint'):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(art/(clip+'.fbx')))
    rig=next(o for o in bpy.context.scene.objects if o.type=='ARMATURE')
    meshes=[o for o in bpy.context.scene.objects if o.type=='MESH']
    start,end=rig.animation_data.action.frame_range
    floor_head=10.;max_ratio=0.;max_corners=0
    for i in range(int(end-start)+1):
        bpy.context.scene.frame_set(i+int(start))
        gait=i/(end-start)
        parts=[]
        for o in meshes:
            obj=o.evaluated_get(bpy.context.evaluated_depsgraph_get())
            verts=np.empty(len(obj.data.vertices)*3,np.float32)
            obj.data.vertices.foreach_get('co',verts)
            world=np.asarray(obj.matrix_world)
            parts.append(verts.reshape(-1,3)@world[:3,:3].T+world[:3,3])
        body=np.vstack(parts)
        for rear,offset in ((False,.50),(True,-.59)):
            phase=gait-(.52/(2.*math.pi) if rear else 0.)
            running=clip=='DuetSprint'
            pitch=math.radians(1.2*math.cos(2.*math.pi*phase)) if running else 0.
            roll=math.radians(2.*math.sin(2.*math.pi*phase)) if running else 0.
            bob=(.0215 if running else .0042)*math.sin(4.*math.pi*phase)
            cp,sp,cr,sr=math.cos(pitch),math.sin(pitch),math.cos(roll),math.sin(roll)
            mat=np.array([[cp,sr*sp,-cr*sp],[0.,cr,sr],[sp,-sr*cp,cr*cp]])
            # Inverse of the assembled shell's rotation about its common axle.
            inside=(body+[offset,0.,-1.05-bob])@mat+[0.,0.,1.05]
            inside=inside[inside[:,2]>1.05]
            x,y,z=inside.T
            assert x.min()>profile[0,0] and x.max()<profile[-1,0],(clip,offset,x.min(),x.max())
            width,top,bottom=(np.interp(x,profile[:,0],profile[:,j]) for j in (1,2,3))
            ellipse=(y/width)**2+((z-.5*(top+bottom))/(.5*(top-bottom)))**2
            max_ratio=max(max_ratio,float(ellipse.max()))
            max_corners=max(max_corners,int(np.sum(ellipse>math.cos(math.pi/32)**2)))
            floor_head=min(floor_head,float((top-z).min()))
    report[clip]={'frames_per_operator':int(end-start)+1,'minimum_overhead_cm':round(floor_head*100,2),
                  'max_squared_normalized_radius':round(max_ratio,5),'outside_vertices_above_belt':max_corners}
    print('COSTUME COVER',report[clip])
    assert max_corners==0 and floor_head>.04,report[clip]
(root/'Saved/Workshop/duet-cover.json').write_text(json.dumps(report,indent=2)+'\n','utf8')
