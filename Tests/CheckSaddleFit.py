"""Measure the sewn panels against evaluated Blender gallop meshes at 32 phases."""
import bpy,json
from pathlib import Path
from mathutils import Vector
from mathutils.bvhtree import BVHTree
root=Path(__file__).resolve().parents[1]
fit=json.loads((root/'Content/Data/saddle_cloths.json').read_text())
for label in ('Horse','Limo','Pony'):
    if label=='Horse':
        bpy.ops.wm.open_mainfile(filepath=str(root/'ArtSource/RigLab/RigLab.blend'))
        rig=bpy.data.objects['HorseRig'];rig.animation_data.action=bpy.data.actions['HorseGallop']
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=str(root/f'ArtSource/FestivalHorses/{label}Gallop.fbx'))
        rig=next(o for o in bpy.data.objects if o.type=='ARMATURE')
    surface=[o for o in bpy.data.objects if o.name in ('Tessalian_horse','QuiltedPad','RearQuiltedPad','SaddleSeat','RearSaddleSeat')]
    points=[Vector((v[0],-v[1],v[2]))*.01 for v in fit['shapes'][label]]
    first,last=rig.animation_data.action.frame_range
    samples=[]
    for step in range(32):
        frame=first+(last-first)*step/32
        bpy.context.scene.frame_set(int(frame),subframe=frame-int(frame))
        verts=[];faces=[];graph=bpy.context.evaluated_depsgraph_get()
        for skin in surface:
            obj=skin.evaluated_get(graph);start=len(verts)
            verts.extend([obj.matrix_world@v.co for v in obj.data.vertices])
            faces.extend([tuple(start+i for i in f.vertices) for f in obj.data.polygons])
        tree=BVHTree.FromPolygons(verts,faces);joint=rig.pose.bones['prop_saddle']
        delta=rig.matrix_world@joint.matrix@joint.bone.matrix_local.inverted()@rig.matrix_world.inverted()
        for side in (0,1):
            sign=1 if side==0 else -1;ray=(delta.to_3x3()@Vector((0,sign,0))).normalized()
            for row in range(1,10,2):
                for col in range(1,14,2):
                    p=delta@points[side*165+row*15+col];hit=tree.ray_cast(p+ray*2,-ray,4)[0]
                    if hit is not None:samples.append((p-hit).dot(ray)*100)
    quantiles=[round(sorted(samples)[int((len(samples)-1)*q)],2) for q in (.05,.5,.95)]
    print('CLOTH_FIT',label,len(samples),'p05,p50,p95',quantiles,flush=True)
    assert len(samples)==2240 and 1.0<=quantiles[0] and quantiles[1]<2.5 and quantiles[2]<4.5

# Check inside each triangle, where a narrow raised hoop could pierce the fabric
# even when all four neighboring grid samples clear the drum or paper shell.
for label in ('ParadeBody','DrumBody'):
    data=json.loads((root/f'ArtSource/EventField/Geometry/{label}.json').read_text())
    points=[];polys=[]
    for face in data['faces']:
        start=len(points)
        points.extend(v[:3] for v in face[1:])
        polys.append(tuple(range(start,len(points))))
    hull=BVHTree.FromPolygons(points,polys)
    grid=[Vector(p)*.01 for p in fit['shapes'][label]]
    gaps=[]
    for k in range(2):
        normal=Vector((0,-1 if k==0 else 1,0))
        for j in range(10):
            for i in range(14):
                a=k*165+j*15+i
                for triangle in ((a,a+16,a+1),(a,a+15,a+16)):
                    centroid=sum((grid[t] for t in triangle),Vector())/3
                    hit=hull.ray_cast(centroid+normal*2,-normal,4)[0]
                    assert hit is not None
                    gaps.append((centroid-hit).dot(normal)*100)
    ordered=sorted(gaps)
    print('COSTUME_CLOTH',label,len(gaps),'min,p50,max cm',
          [round(t,2) for t in (ordered[0],ordered[len(ordered)//2],ordered[-1])],flush=True)
    assert len(gaps)==560 and min(gaps)>.05 and max(gaps)<6

# Inspect the actual static horse mask. Rear edges of its cheeks are cut on a
# diagonal, so a centre on the volume's bounding box need not be inside the hood.
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=str(root/'ArtSource/FestivalHorses/TrunkHorseMask.fbx'))
mask=next(o for o in bpy.data.objects if o.type=='MESH')
vertices=[mask.matrix_world@v.co for v in mask.data.vertices]
polys=[tuple(p.vertices) for p in mask.data.polygons]
used={i for face in polys for i in face}
length=max(vertices[i].x for i in used)-min(vertices[i].x for i in used)
scale=64.8626/length
tree=BVHTree.FromPolygons([v*scale for v in vertices],polys)
for z in (-7.,-4.,0.,1.,3.):
    sides=[tree.ray_cast(Vector((16.,s*40,z)),Vector((0.,-s,0.)),80.)[0] for s in (-1,1)]
    assert sides[0] is not None and sides[1] is not None
    assert sides[0].y < -7 and sides[1].y > 7
print('MASK_MOUNT two closed sides across 10 source cm around the trunk socket',flush=True)
