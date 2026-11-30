import bpy
import json
import numpy as np
from pathlib import Path
base=Path(__file__).resolve().parents[1]/'ArtSource/RigLab'
sc=bpy.context.scene
h=bpy.data.objects['Tessalian_horse'];rig=bpy.data.objects['HorseRig']
names=['Horse_Hoof_back_R','Horse_Hoof_back_L','Horse_Hoof_R','Horse_Hoof_L']
verts={n:[] for n in names}
for v in h.data.vertices:
    dominant=h.vertex_groups[max(v.groups,key=lambda g:g.weight).group].name
    if dominant in verts:verts[dominant].append(v.index)
positions={n:[] for n in names}
tip=[];eyes=[];match=[];floor=[]
for i in range(121):
    frame=(i/120)*14
    sc.frame_set(int(frame),subframe=frame-int(frame))
    obj=h.evaluated_get(bpy.context.evaluated_depsgraph_get())
    p=np.array([list(v.co) for v in obj.data.vertices])
    nose=rig.pose.bones['PhotoNose'].matrix.translation
    tip.append(tuple(nose));eyes.append(tuple(bpy.data.objects['RiderRig'].pose.bones['CameraEye'].matrix.translation))
    height=p[:,2];floor.append(height.min())
    match.append(p[p[:,2]>1.0,0].max()-nose.x)
    for n in names:
        hoof=p[verts[n]]
        positions[n].append((hoof[:,0].mean(),hoof[:,2].min()))
report={'strideDuration':14/24,'noseRangeCm':[round(x*100,2) for x in (np.min(tip,0)[0],np.max(tip,0)[0])],
        'noseToSurfaceErrorMaxCm':round(100*max(abs(x) for x in match),2),
        'eyeBoundsCm':[list(np.round(100*x,2)) for x in (np.min(eyes,0),np.max(eyes,0))],
        'hoofFloorMinCm':round(min(floor)*100,2),'contacts':{}}
for n in names:
    xz=np.array(positions[n]); z=xz[:-1,1];x=xz[:,0]
    contact=z<.035
    starts=np.where(contact & ~np.roll(contact,1))[0]
    valid=contact & np.roll(contact,-1) & (np.diff(x)<0)
    speed=np.median(-np.diff(x)[valid]*120/sc.frame_end*24)
    report['contacts'][n]={'landPhases':list(starts/120),'strideFromPlantedHoofM':round(float(speed*14/24),2)}
report['medianStrideM']=round(np.median([x['strideFromPlantedHoofM'] for x in report['contacts'].values()]),2)
(base/'geometry.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
print('GEOMETRY',json.dumps(report))
