"""Bake phase-dependent sewn blankets directly on the exported animal FBX surfaces."""
from pathlib import Path
import math
import struct
import sys
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

root=Path(__file__).resolve().parents[1]
sizes=[('Bell',-.25,.83,.39),('Tempo',-.20,.78,.35),('Tuba',-.17,.85,.47)]
frames=64; cols,rows=15,11
dest=root/'Content/Data/animal_saddles.bin'
output=bytearray(b'SDC1')
review='--check' in sys.argv

def make_tree(rig,meshes,clipframe):
    f=int(clipframe);bpy.context.scene.frame_set(f,subframe=clipframe-f)
    dg=bpy.context.evaluated_depsgraph_get();verts=[];polys=[]
    for mesh in meshes:
        ob=mesh.evaluated_get(dg);start=len(verts)
        for v in ob.data.vertices:
            p=ob.matrix_world@v.co;verts.append((p.x,-p.y,p.z))
        polys.extend([tuple(start+i for i in p.vertices) for p in ob.data.polygons])
    return BVHTree.FromPolygons(verts,polys)

def project(tree,xc,width,depth):
    points=[];axes=[]
    for s in (-1,1):
        for row in range(rows):
            v=row/(rows-1);angle=.012+1.77*v
            vector=Vector((0,s*math.sin(angle),math.cos(angle)))
            for col in range(cols):
                u=col/(cols-1)
                # Rounded skirt edge, kept behind the knees and in front of the hocks.
                x=xc+(u-.5)*width*s*(.94+.06*math.sin(math.pi*v))
                dorsal=[tree.ray_cast(Vector((x,side,6)),Vector((0,0,-1)),12)[0] for side in (0.,-.023,.023)]
                top=max((p for p in dorsal if p is not None),key=lambda p:p.z,default=None)
                if top is None:raise ValueError(('missing spine',x))
                origin=Vector((x,0,top.z-depth))
                hit=tree.ray_cast(origin+vector*4,-vector,8)[0]
                if hit is None:
                    nearby=[tree.ray_cast(origin+Vector((dx,0,0))+vector*4,-vector,8)[0] for dx in (-.012,.012,-.035,.035)]
                    hits=[p for p in nearby if p is not None and p.y*s>0]
                    if not hits:raise ValueError(('missing flank',x,v,s,top.z))
                    hit=sum(hits,Vector((0,0,0)))/len(hits);hit.x=x
                points.append(tuple(hit+vector*.011));axes.append(tuple(vector))
    return np.asarray(points),np.asarray(axes)

triangles=[]
for side in range(2):
    for j in range(rows-1):
        for i in range(cols-1):
            a=side*rows*cols+j*cols+i
            triangles.extend(((a,a+cols+1,a+1),(a,a+cols,a+cols+1)))
triangles=np.asarray(triangles)

def clear_folds(tree,points,axes):
    # Chords across convex shoulders and rippled hides can cut below the skin even
    # when their ends are clear. Measure inside each rendered triangle as well.
    lift=np.zeros(len(points))
    directions=axes[triangles].mean(axis=1)
    directions/=np.linalg.norm(directions,axis=1)[:,None]
    for weights in ((1/3,1/3,1/3),(.6,.2,.2),(.2,.6,.2),(.2,.2,.6)):
        spots=np.einsum('tvc,v->tc',points[triangles],weights)
        shortfall=np.zeros(len(spots))
        for idx,(p,d) in enumerate(zip(spots,directions)):
            origin=Vector(p);radial=Vector(d)
            hit=tree.ray_cast(origin+radial*.15,-radial,.45)[0]
            if hit is not None:shortfall[idx]=max(0.,.008-(origin-hit).dot(radial))
        for corners in triangles.T:np.maximum.at(lift,corners,shortfall)
    return points+axes*(lift*1.05)[:,None]

for name,xc,width,depth in sizes:
    for clip in ('Idle','Run'):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=str(root/f'ArtSource/EventField/{name}{clip}.fbx'))
        rig=next(o for o in bpy.data.objects if o.type=='ARMATURE')
        meshes=[o for o in bpy.data.objects if o.type=='MESH']
        first,last=rig.animation_data.action.frame_range;bank=[]
        for i in range(frames):
            tree=make_tree(rig,meshes,first+(last-first)*i/frames)
            pts,ray=project(tree,xc,width,depth)
            pts=clear_folds(tree,pts,ray);bank.append(pts)
            output.extend(np.round(pts*1000).astype('<i2').tobytes())
        if review:
            gaps=[]
            for i in range(frames):
                tree=make_tree(rig,meshes,first+(last-first)*(i+.5)/frames)
                actual,ray=project(tree,xc,width,depth)
                prediction=(bank[i]+bank[(i+1)%frames])*.5
                gaps.extend((1.1+np.sum((prediction-actual)*ray,axis=1)*100).tolist())
            print('CLOTH_INTERVAL',name,clip,'signed cm median/p05/p95',np.round(np.percentile(gaps,[50,5,95]),3),flush=True)
            assert np.percentile(gaps,5)>0.
if len(output)!=4+len(sizes)*2*frames*rows*cols*2*3*2:raise RuntimeError('Incomplete garment bank')
dest.write_bytes(output)
print('FITTED_BLANKETS',len(output),flush=True)
