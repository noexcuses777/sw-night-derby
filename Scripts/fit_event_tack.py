"""Fit the saddle and side numbers to animated surfaces, including sparse skins."""
import ast
import json
from pathlib import Path
import numpy as np
from riglab_gltf import Scene

root=Path(__file__).resolve().parents[1]
src=root/"ArtSource/EventField"
design_file=Path(__file__).with_name("build_event_species.py")
designs=next(ast.literal_eval(e.value) for e in ast.parse(design_file.read_text("utf8")).body
             if isinstance(e,ast.Assign) and getattr(e.targets[0],"id","")=="designs")

def intersections(triangles,x,y,axis):
    a,b,c=triangles.transpose(1,0,2)
    i,j,k=axis
    bx,by=b[:,i]-a[:,i],b[:,j]-a[:,j]
    cx,cy=c[:,i]-a[:,i],c[:,j]-a[:,j]
    dx,dy=x-a[:,i],y-a[:,j]
    det=bx*cy-by*cx
    valid=np.abs(det)>1.e-10
    inv=np.divide(1.,det,out=np.zeros_like(det),where=valid)
    u=(dx*cy-dy*cx)*inv;v=(dy*bx-dx*by)*inv
    inside=valid & (u>=-1e-6) & (v>=-1e-6) & (u+v<=1.+1e-6)
    return (a[:,k]+u*(b[:,k]-a[:,k])+v*(c[:,k]-a[:,k]))[inside]

rows={}
for key,(label,scale,seat_x,_) in designs.items():
    scene=Scene(src/"Source"/(key+".glb"))
    nodes=[i for i,n in enumerate(scene.nodes) if "mesh" in n and "skin" in n]
    big=max(nodes,key=lambda i:len(scene.posed(i,scene.world("idle",0))))
    indices={i:scene.access(scene.doc["meshes"][scene.nodes[i]["mesh"]]["primitives"][0]["indices"]).reshape(-1,3) for i in nodes}
    row={};widths=[]
    for clip in ("idle","run"):
        frames=max(8,round(scene.duration(clip)*24));samples=[];absolute=[]
        for k in range(frames):
            w=scene.world(clip,scene.duration(clip)*k/frames)
            skins={i:scene.posed(i,w)[:,[2,0,1]]*scale for i in nodes}
            triangles=np.concatenate([pts[indices[i]] for i,pts in skins.items()])
            pts=skins[big]
            near=pts[(np.abs(pts[:,0]-seat_x)<.27)&(np.abs(pts[:,1])<.42)]
            if not len(near):near=pts[np.argsort(abs(pts[:,0]-seat_x))[:16]]
            old=np.percentile(near[:,2],95)+.02
            hits=intersections(triangles,seat_x,0,(0,1,2))
            if not len(hits):raise ValueError((key,clip,k,"missing saddle surface"))
            z=float(hits.max())+.015
            samples.append(round(float((z-old)*100),2));absolute.append(round(z*100,1))
            # Sample the outermost mesh point behind the rider, over the whole bib.
            xleft=seat_x-.42;xright=seat_x-.06
            for x in (xleft,(xleft+xright)/2,xright):
                for h in (z-.27,z-.16,z-.05):
                    hits=intersections(triangles,x,h,(0,2,1))
                    if len(hits):widths.append(abs(hits).max()*100.)
        row[clip]=samples
        print(label,clip,"dorsal cm",min(absolute),max(absolute),"offset cm",min(samples),max(samples))
    row["bibWidthCm"]=round(float(np.percentile(widths,99))+3,1) if widths else 36.
    rows[label]=row
(src/"saddle-fit.json").write_text(json.dumps(rows,indent=2)+"\n","utf8")
