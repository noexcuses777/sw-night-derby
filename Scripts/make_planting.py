"""Prepare licensed mid/far LOD foliage from the three bundled uncompressed static GLBs."""
from pathlib import Path
import json
import math
import random
import struct

def world_point(node,p):
    x,y,z,w=node.get("rotation",(0,0,0,1))
    a,b,c=[u*v for u,v in zip(p,node.get("scale",(1,1,1)))]
    tx,ty,tz=node.get("translation",(0,0,0))
    # Quaternion-vector rotation using two cross products.
    qx,qy,qz=2*(y*c-z*b),2*(z*a-x*c),2*(x*b-y*a)
    return (tx+a+w*qx+y*qz-z*qy,ty+b+w*qy+z*qx-x*qz,tz+c+w*qz+x*qy-y*qx)

def tree_mesh(source,Mesh,name,height,palette):
    buf=source.read_bytes()
    n=struct.unpack_from("<I",buf,12)[0]
    scene=json.loads(buf[20:20+n]);payload=memoryview(buf)[28+n:]
    def values(i):
        a=scene["accessors"][i];v=scene["bufferViews"][a["bufferView"]]
        width={"VEC3":3,"VEC2":2,"SCALAR":1}[a["type"]]
        fmt="<"+{5126:"f",5125:"I",5123:"H",5121:"B"}[a["componentType"]]*width
        offset=a.get("byteOffset",0)+v.get("byteOffset",0)
        stride=v.get("byteStride",struct.calcsize(fmt))
        return [struct.unpack_from(fmt,payload,offset+j*stride) for j in range(a["count"])]
    patches=[]
    def visit(i,parents):
        node=scene["nodes"][i];chain=[node,*parents]
        for prim in scene["meshes"][node["mesh"]]["primitives"] if "mesh" in node else ():
            pts=[]
            for p in values(prim["attributes"]["POSITION"]):
                for t in chain:p=world_point(t,p)
                pts.append((p[2],p[0],p[1]))
            mat=scene["materials"][prim["material"]]
            index=mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]
            img=scene["images"][scene["textures"][index]["source"]]
            slot="Plant_"+img["name"]
            view=scene["bufferViews"][img["bufferView"]];off=view.get("byteOffset",0)
            (source.parent/(slot+".png")).write_bytes(payload[off:off+view["byteLength"]])
            palette[slot]=[.14,.22,.08,.85,0]
            patches.append((slot,pts,values(prim["attributes"]["TEXCOORD_0"]),[e[0] for e in values(prim["indices"])]))
        for c in node.get("children",()):visit(c,chain)
    for n in scene["scenes"][0]["nodes"]:visit(n,[])
    z=[v[2] for _,p,_,_ in patches for v in p]
    scale=height/(max(z)-min(z));floor=min(z)
    out=Mesh(name)
    for slot,p,uv,indices in patches:
        for k in range(0,len(indices),3):
            idx=indices[k:k+3]
            out.face(slot,[(p[i][0]*scale,p[i][1]*scale,(p[i][2]-floor)*scale) for i in idx],[uv[i] for i in idx])
    out.save()

def add_planting(Mesh,place,palette,track):
    root=Path(__file__).resolve().parents[1]/"ArtSource"/"Planting"
    names=["ParkOak","ParkPoplar","ParkPine"]
    for name,src,height in zip(names,("oak-new","poplar","aleppo-pine"),(11.8,14.3,9.2)):
        tree_mesh(root/("flora-trees-"+src+".glb"),Mesh,name,height,palette)
    rng=random.Random(38791)
    for s in range(0,1200,11):
        lateral=rng.uniform(68,84) if 0<=s<155 or s>1040 else rng.uniform(31,63)
        x,y,_=track(s+rng.uniform(-3,3),lateral)
        size=rng.uniform(.78,1.18)
        place(rng.choice(names),x,y,-.05,rng.uniform(0,359),size,size,size*rng.uniform(.93,1.09))
    for i in range(30):
        s=310+i*6.4
        x,y,_=track(s,-rng.uniform(29,46))
        k=rng.uniform(.54,1.05)
        place(rng.choice(names),x,y,-.05,rng.uniform(0,359),k,k,k)

