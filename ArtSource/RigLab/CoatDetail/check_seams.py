"""Read the saved PNGs back and sample both sides of physical, split-UV edges."""
from collections import defaultdict
import json
from pathlib import Path
import bpy
import numpy as np

out=Path(__file__).resolve().parent
mesh=bpy.data.objects["Tessalian_horse"].data
mesh.calc_loop_triangles()
uvs=mesh.uv_layers.active.data
edges=defaultdict(list)
for tr in mesh.loop_triangles:
    ids=list(tr.vertices)
    xyz=[tuple(np.round(mesh.vertices[i].co[:],4)) for i in ids]
    uv=[np.array(uvs[k].uv) for k in tr.loops]
    for a,b,c in [(0,1,2),(1,2,0),(2,0,1)]:
        if xyz[a]==xyz[b]:
            continue
        if xyz[a]>xyz[b]:
            a,b=b,a
        edges[(xyz[a],xyz[b])].append((uv[a],uv[b],uv[c]))


def pixels(path):
    img=bpy.data.images.load(str(path),check_existing=True)
    img.colorspace_settings.name="Non-Color"
    w,h=img.size
    data=np.empty(w*h*4,np.float32)
    img.pixels.foreach_get(data)
    return data.reshape(h,w,4)


def sample(img,uv):
    h,w=img.shape[:2]
    x,y=np.clip(uv*np.array([w,h])-.5,0,[w-1,h-1])
    ix,iy=int(x),int(y)
    jx,jy=min(w-1,ix+1),min(h-1,iy+1)
    dx,dy=x-ix,y-iy
    return (img[iy,ix]*(1-dx)+img[iy,jx]*dx)*(1-dy)+(img[jy,ix]*(1-dx)+img[jy,jx]*dx)*dy


def normalized(n):
    return n/max(1.e-7,np.linalg.norm(n))


base=pixels(Path(bpy.data.filepath).parent/"Textures/horse_norm.png")
normal=pixels(out/"CoatMicroNormal_GL.png")
rough=pixels(out/"CoatMicroRoughness.png")
size=np.array([normal.shape[1],normal.shape[0]])
rows=[]
outliers=[]
physical_edges=0
for edge, sides in edges.items():
    if len(sides)!=2:
        continue
    a,b=sides
    if max(np.linalg.norm((a[i]-b[i])*size) for i in (0,1)) < 8.:
        continue
    physical_edges+=1
    for t in (.25,.5,.75):
        hits=[]
        for p,q,r in sides:
            edge_uv=p*(1-t)+q*t
            inner=edge_uv+normalized((r-edge_uv)*size)/size
            org=normalized(2*sample(base,inner)[:3]-1)
            cur=normalized(2*sample(normal,inner)[:3]-1)
            angle=np.degrees(np.arccos(np.clip(np.dot(org,cur),-1,1)))
            hits.append((angle,float(sample(rough,inner)[0]),inner.round(8).tolist(),
                         np.round(org,6).tolist(),np.round(cur,6).tolist()))
        row=(max(h[0] for h in hits),abs(hits[0][1]-hits[1][1]))
        rows.append(row)
        if row[0]>9 or row[1]>.035:
            mid=np.round(np.array(edge[0])*(1-t)+np.array(edge[1])*t,3).tolist()
            outliers.append((np.round(row,4).tolist(),mid,
                hits))
rows=np.array(rows)
assert len(rows)>0
result=dict(physical_split_uv_edges=physical_edges,paired_probe_points=len(rows),sample_offset_texels=1,
     max_angular_change_on_either_side_deg_p50_p95_max=np.percentile(rows[:,0],[50,95,100]).round(4).tolist(),
     roughness_across_sides_abs_p50_p95_max=np.percentile(rows[:,1],[50,95,100]).round(4).tolist())
(out/"seam_outliers.json").write_text(json.dumps(outliers,indent=2),encoding="utf8")
(out/"seam_measurements.json").write_text(json.dumps(result,indent=2),encoding="utf8")
print("PHYSICAL_UV_SEAMS",result,flush=True)
