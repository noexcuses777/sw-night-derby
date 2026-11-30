"""Blender -b -P Tests/CheckDuetFall.py -- [FBX directory]. Measures independently imported FBXs."""
from pathlib import Path
import json
import math
import sys
import bpy
import numpy as np

root=Path(__file__).resolve().parents[1]
args=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
src=Path(args[0]) if args else root/'ArtSource/DuetHorse'
report={}

for role,side in [('Front','L'),('Rear','R')]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(src/f'Duet{role}Fall.fbx'))
    rig=next(o for o in bpy.context.scene.objects if o.type=='ARMATURE')
    suit=max((o for o in bpy.context.scene.objects if o.type=='MESH' and o.vertex_groups.get('foot_L') is not None),
             key=lambda o:len(o.data.vertices))
    costume=[o for o in bpy.context.scene.objects if o.type=='MESH']
    def vertices(o):
        ob=o.evaluated_get(bpy.context.evaluated_depsgraph_get())
        xyz=np.empty(3*len(ob.data.vertices),np.float32)
        ob.data.vertices.foreach_get('co',xyz)
        m=np.asarray(ob.matrix_world,dtype=np.float64)
        return (xyz.reshape(-1,3)@m[:3,:3].T+m[:3,3])*100.
    def group(n):
        ids={g.index for g in suit.vertex_groups if g.name==n or
             (g.name.endswith('_'+n[-1]) and g.name.startswith(('finger','thumb') if n.startswith('hand') else ('toe',)))}
        return np.array([v.index for v in suit.data.vertices if sum(g.weight for g in v.groups if g.group in ids)>.55])
    def bone(n):
        return np.asarray(rig.matrix_world@rig.pose.bones[n].matrix.translation)*100.
    sides=(side,'R' if side=='L' else 'L')
    g={p+s:group(p+s) for s in sides for p in ('hand_','foot_')}
    records=[]
    prior={}
    rotation_step={}
    lowest=(1e6,None,None)
    start,end=rig.animation_data.action.frame_range
    for i in range(int(end-start)+1):
        t=i/(end-start)
        bpy.context.scene.frame_set(int(start)+i)
        for joint in ('hip','spine','spine1','chest','neck','head',
                      'thigh_L','leg_L','foot_L','thigh_R','leg_R','foot_R',
                      'arm_L','forearm_L','hand_L','arm_R','forearm_R','hand_R'):
            q=rig.pose.bones[joint].matrix_basis.to_quaternion()
            if joint in prior:
                angle=2.*math.degrees(math.acos(min(1.,abs(q.dot(prior[joint])))))
                best=rotation_step.get(joint,(0.,0))
                if angle>best[0]:rotation_step[joint]=(angle,i)
            prior[joint]=q
        body=vertices(suit)
        floor_index=int(body[:,2].argmin())
        if body[floor_index,2]<lowest[0]:
            v=suit.data.vertices[floor_index]
            dominant=max(v.groups,key=lambda g:g.weight)
            lowest=(body[floor_index,2],round(t,3),suit.vertex_groups[dominant.group].name)
        fields={'phase':t,'ground':min(float(vertices(o)[:,2].min()) for o in costume),'hip':float(bone('hip')[2])}
        for s in sides:
            for p in ('hand_','foot_'):
                fields[p+s]=float(body[g[p+s],2].min())
                fields[p+s+'_xyz']=bone(p+s)
            a,b,c=(bone(k+s) for k in ('thigh_','leg_','foot_'))
            fields['knee_'+s]=float(b[2])
            fields['knee_angle_'+s]=math.degrees(math.acos(np.clip(np.dot(a-b,c-b)/(np.linalg.norm(a-b)*np.linalg.norm(c-b)),-1.,1.)))
        records.append(fields)
    def span(k,lo=0,hi=1):
        v=[r[k] for r in records if lo<=r['phase']<=hi]
        return [round(float(min(v)),2),round(float(max(v)),2)]
    def drift(k,lo,hi):
        vals=np.array([r[k] for r in records if lo<=r['phase']<=hi])
        return round(float(np.linalg.norm(vals-vals[0],axis=1).max()),2)
    def race_time(phase):
        alpha=.047+.953*phase if role=='Rear' else phase
        return 4.95*alpha*(.15+.85*alpha)
    air_duration=sum(race_time(b['phase'])-race_time(a['phase'])
                     for a,b in zip(records,records[1:])
                     if min(a['ground'],b['ground'])>20. and .14<=a['phase']<.42)
    result={
        'samples':len(records),'floor_cm':span('ground'),'hip_cm':span('hip'),
        'lowest_suit_vertex':{'phase':lowest[1],'bone':lowest[2]},
        'flight_clearance_cm': max(r['ground'] for r in records if .20<=r['phase']<=.40),
        'flight_over_20cm_seconds':round(air_duration,4),
        'bracing_palm_floor_cm':span('hand_'+side,.451,.553),
        'planted_palm_drift_cm':drift('hand_'+side+'_xyz',.451,.553),
        'forward_boot_floor_cm':span('foot_'+sides[1],.45,.84),
        'forward_ankle_drift_cm':drift('foot_'+sides[1]+'_xyz',.45,.84),
        'folded_knee_height_cm':span('knee_'+side,.45,.54),
        'inside_knee_angle_deg':span('knee_angle_'+side),'outside_knee_angle_deg':span('knee_angle_'+sides[1])}
    result['largest_joint_step_deg']={joint:{'degrees':round(value,2),'frame':frame}
                                      for joint,(value,frame) in rotation_step.items()}
    report[role]=result
    print('DUET_SUPPORT',role,result,flush=True)
    assert result['samples']==205, result
    assert result['flight_clearance_cm']>50. and result['flight_over_20cm_seconds']>.38, result
    assert result['floor_cm'][0] > -.5, result
    for band in ('bracing_palm_floor_cm','forward_boot_floor_cm'):
        lo,hi=result[band]
        assert -.5 < lo <= hi < 1.5, result
    assert max(result[k] for k in ('planted_palm_drift_cm','forward_ankle_drift_cm')) < 1., result
    assert 4. < result['folded_knee_height_cm'][0] <= result['folded_knee_height_cm'][1] < 12., result
    for band in ('inside_knee_angle_deg','outside_knee_angle_deg'):
        lo,hi=result[band]
        assert 30. < lo <= hi < 179.9, result
    assert max(step['degrees'] for step in result['largest_joint_step_deg'].values()) < 20., result
report_file=root/'Saved/Workshop/duet-contact.json'
report_file.parent.mkdir(exist_ok=True,parents=True)
report_file.write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
