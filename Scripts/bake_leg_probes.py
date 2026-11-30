"""Choose distributed actual inner leg and boot vertices and preserve their FBX skin weights."""
from pathlib import Path
import bpy,numpy as np
p=Path(__file__).resolve().parents[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=str(p/'ArtSource/TrackSkins/TrackRider.fbx'))
r=next(o for o in bpy.data.objects if o.type=='ARMATURE')
skin=bpy.data.objects['m_tunic_short']
verts=[];weights=[];sides=[];parts=[];names=[]
for side in ('L','R'):
    rows=[]
    for v in skin.data.vertices:
        w={skin.vertex_groups[g.group].name:g.weight for g in v.groups if g.weight>.00005}
        near=sum(w.get(q+'_'+side,0) for q in ('thigh','leg','foot','Flex_leg'))
        if near<.52:continue
        pos=skin.matrix_world@v.co*100
        rows.append((v.index,np.array((pos.x,-pos.y,pos.z)),w))
    xyz=np.asarray([r[1] for r in rows]); ids=[]
    for part in ('thigh','leg','foot'):
        choices=[i for i,row in enumerate(rows) if max(row[2],key=row[2].get).replace('Flex_','')==part+'_'+side]
        if not choices:continue
        pts=xyz[choices]
        # Include all extrema and distribute the remaining samples over the skin.
        keep=list(dict.fromkeys(np.concatenate((pts.argmin(axis=0),pts.argmax(axis=0))).tolist()))
        closest=np.min(np.linalg.norm(pts[None,:,:]-pts[keep,None,:],axis=2),axis=0)
        while len(keep)<min(28,len(pts)) and closest.max()>2.0:
            idx=int(closest.argmax());keep.append(idx);closest=np.minimum(closest,np.linalg.norm(pts-pts[idx],axis=1))
        for i in keep:
            _,point,raw=rows[choices[i]]
            den=sum(raw.values())
            start=len(weights)
            for n,w in raw.items():
                if n not in names:names.append(n)
                weights.append((names.index(n),w/den))
            parts.append((point,start,len(weights)-start,('thigh','leg','foot').index(part)))
    sides.append(len(parts))
def group(n):
    return 3 if n.startswith('foot_') else 2 if n.startswith(('leg_','Flex_leg_')) else 1 if n.startswith('thigh_') else 0
s='// Measured from clothed TrackRider skin by Scripts/bake_leg_probes.py. Component centimetres.\n'
s+='static const FName ProbeBones[]={'+','.join('TEXT("'+n+'")' for n in names)+'};\n'
s+='static constexpr uint8 Branch[]={'+','.join(str(group(n)) for n in names)+'};\n'
s+='static constexpr FWeight SkinWeights[]={'+','.join('{%d,%.7ff}'%w for w in weights)+'};\n'
s+='static constexpr FProbe SkinProbes[]={\n'+',\n'.join('{%.5ff,%.5ff,%.5ff,%d,%d,%d}'%(*p,i,w,g) for p,i,w,g in parts)+'};\n'
s+='static constexpr int SideOffsets[]={0,%d,%d};\n'%tuple(sides)
(p/'Source/OddDerby/MountLegSamples.inl').write_text(s,encoding='utf8')
print('SW16_LEG_SAMPLES',len(parts),names)
