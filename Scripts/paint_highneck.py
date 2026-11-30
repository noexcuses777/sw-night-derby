"""Paint a rosetted coat in body space, bake into the real horse's UV islands."""
from pathlib import Path
import math
import bpy
import numpy as np
root=Path(__file__).resolve().parents[1]
src=root/"ArtSource/RigLab"
bpy.ops.wm.open_mainfile(filepath=str(src/"RigLab.blend"))
im=bpy.data.images.load(str(src/"Textures/horse_gray.png"))
w,h=im.size[:];pixels=np.empty(w*h*4,dtype=np.float32);im.pixels.foreach_get(pixels)
pixels=pixels.reshape(h,w,4)
mesh=bpy.data.objects["Tessalian_horse"];mesh.data.calc_loop_triangles()
xyz=np.asarray([list(v.co) for v in mesh.data.vertices]);uv=mesh.data.uv_layers.active
for v in mesh.data.vertices:
    lift=0.
    for g in v.groups:
        n=mesh.vertex_groups[g.group].name
        weight=1 if "Head" in n or "ear" in n else .70 if n=="Horse_Neck_2" else .34 if n=="Horse_Neck_1" else 0.
        lift+=g.weight*weight
    xyz[v.index]+=(.22*lift,0,1.24*lift)

rng=np.random.default_rng(345);seeds=rng.uniform((-1.18,-.5,.38),(2.32,.5,3.58),(320,3))
shades=rng.uniform(.70,1.13,len(seeds))
for tri in mesh.data.loop_triangles:
    uvpoints=np.array([tuple(uv.data[i].uv) for i in tri.loops])*np.array([w,h])
    lo=np.maximum(np.floor(uvpoints.min(0)).astype(int),0);hi=np.minimum(np.ceil(uvpoints.max(0)).astype(int),[w-1,h-1])
    x,y=np.meshgrid(np.arange(lo[0],hi[0]+1),np.arange(lo[1],hi[1]+1))
    d=uvpoints[1:]-uvpoints[0];det=np.linalg.det(d)
    if abs(det)<1e-8:continue
    weights=(np.stack([x+.5,y+.5],axis=-1)-uvpoints[0])@np.linalg.inv(d)
    inside=(weights.min(-1)>=-1.e-6)&(weights.sum(-1)<=1.00001)
    y=y[inside];x=x[inside];weights=weights[inside]
    if not len(x):continue
    world=xyz[np.array(tri.vertices)];points=world[0]+weights@(world[1:]-world[0])
    for j in range(0,len(x),2048):
        q=points[j:j+2048];xx=x[j:j+2048];yy=y[j:j+2048]
        d2=((q[:,None,:]-seeds[None,:,:])**2).sum(-1)
        nearest=d2.argmin(-1);dist=np.sqrt(np.partition(d2,1,axis=1)[:,:2])
        fill=np.clip((dist[:,1]-dist[:,0]-.01)/.026,0,1)
        facial=np.clip((q[:,0]-1.3)*3,0,1)
        gate=np.clip((q[:,2]-.45)*2.2,0,1)*(1-facial)
        shade=np.sqrt(np.clip(pixels[yy,xx,:3].mean(1),.004,1.))[:,None]
        cream=np.array([1.15,.75,.41]);chestnut=np.array([.57,.235,.087])
        colour=cream[None,:]*(1-fill[:,None])+chestnut[None,:]*(fill*shades[nearest])[:,None]
        base=shade*np.array([.92,.55,.32]);target=shade*colour
        pixels[yy,xx,:3]=base*(1-gate[:,None])+target*gate[:,None]
im.pixels.foreach_set(pixels.ravel());im.update()
im.filepath_raw=str(root/"ArtSource/FestivalHorses/TowerCoat.png");im.file_format="PNG";im.save()
