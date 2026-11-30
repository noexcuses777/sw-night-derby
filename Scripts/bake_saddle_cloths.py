"""Blender 3.3 --background --python: fit two sewn flanks to the real exported geometry."""
from pathlib import Path
import json
import sys
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

root = Path(__file__).resolve().parents[1]
geo = root / 'ArtSource/EventField/Geometry'
across, down = 14, 10

def horse_tree(name):
    if name == 'Horse':
        bpy.ops.wm.open_mainfile(filepath=str(root/'ArtSource/RigLab/RigLab.blend'))
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=str(root/f'ArtSource/FestivalHorses/{name}.fbx'))
    verts, faces = [], []
    for obj in bpy.data.objects:
        if obj.name not in ('Tessalian_horse','QuiltedPad','RearQuiltedPad'):
            continue
        start = len(verts)
        # Restore UE centimetres and the FBX factory's handedness change.
        points = [obj.matrix_world @ v.co for v in obj.data.vertices]
        verts.extend([(p.x, -p.y, p.z) for p in points])
        faces.extend([tuple(start+i for i in f.vertices) for f in obj.data.polygons])
    return BVHTree.FromPolygons(verts,faces)

def costume_tree(name):
    form=root/'ArtSource/DuetHorse/DuetRear.json' if name=='ParadeBody' else geo/(name+'.json')
    data = json.loads(form.read_text())
    verts, faces = [], []
    for face in data['faces']:
        start=len(verts)
        verts.extend(p[:3] for p in face[1:])
        faces.append(tuple(range(start,len(verts))))
    return BVHTree.FromPolygons(verts,faces)

def panel(tree,xcenter,zcenter,width,height,clearance=.007):
    result=[]
    for sign in (-1,1):
        for j in range(down+1):
            for i in range(across+1):
                x=xcenter+(i/across-.5)*width*sign
                z=zcenter+(.5-j/down)*height
                p,normal,index,dist=tree.ray_cast(Vector((x,sign*4.,z)),Vector((0,-sign,0)),8.)
                if p is None or p.y*sign<=0:
                    raise ValueError(f'No fabric support at {x:.3f}, {z:.3f} (side {sign})')
                # A few mm of textile thickness over the actual coat or prop.
                p.y+=sign*clearance
                result.append([round(v*100,3) for v in p])
    return result

def cover_gait(label,coordinates):
    # Sample the animated coat and tack in the saddle's own coordinate system.
    # A little local easing of the highest samples prevents facets of the flank
    # poking through the cloth during the suspension/weight-bearing transition.
    envelope=np.zeros(len(coordinates))
    for clip in ('Idle','Gallop'):
        if label=='Horse':
            bpy.ops.wm.open_mainfile(filepath=str(root/'ArtSource/RigLab/RigLab.blend'))
            rig=bpy.data.objects['HorseRig'];rig.animation_data.action=bpy.data.actions['Horse'+clip]
        else:
            bpy.ops.wm.read_factory_settings(use_empty=True)
            bpy.ops.import_scene.fbx(filepath=str(root/f'ArtSource/FestivalHorses/{label}{clip}.fbx'))
            rig=next(o for o in bpy.data.objects if o.type=='ARMATURE')
        surfaces=[o for o in bpy.data.objects if o.name in ('Tessalian_horse','QuiltedPad','RearQuiltedPad','SaddleSeat','RearSaddleSeat')]
        points=[Vector((p[0],-p[1],p[2]))*.01 for p in coordinates];first,last=rig.animation_data.action.frame_range
        for frame in range(36):
            t=first+(last-first)*frame/36; bpy.context.scene.frame_set(int(t),subframe=t-int(t))
            verts=[];faces=[];graph=bpy.context.evaluated_depsgraph_get()
            for surface in surfaces:
                obj=surface.evaluated_get(graph);start=len(verts)
                verts.extend([obj.matrix_world@v.co for v in obj.data.vertices])
                faces.extend([tuple(start+i for i in f.vertices) for f in obj.data.polygons])
            tree=BVHTree.FromPolygons(verts,faces);joint=rig.pose.bones['prop_saddle']
            delta=rig.matrix_world@joint.matrix@joint.bone.matrix_local.inverted()@rig.matrix_world.inverted()
            for idx,p in enumerate(points):
                sign=1 if idx<(across+1)*(down+1) else -1
                ray=(delta.to_3x3()@Vector((0,sign,0))).normalized();at=delta@p
                hit=tree.ray_cast(at+ray*2,-ray,4)[0]
                if hit is not None:envelope[idx]=max(envelope[idx],(hit-at).dot(ray)*100)
    grid=envelope.reshape((2,down+1,across+1))
    padded=np.pad(grid,((0,0),(1,1),(1,1)),mode='edge')
    neighbourhood=np.maximum.reduce([padded[:,j:j+down+1,i:i+across+1] for j in range(3) for i in range(3)])
    margins=(.8*grid+.2*neighbourhood).flatten()+1.40
    for idx,p in enumerate(coordinates):
        p[1]+=float(margins[idx])*(-1 if idx<(across+1)*(down+1) else 1)
    return coordinates

target=root/'Content/Data/saddle_cloths.json'
if '--costume' in sys.argv:
    layout=json.loads(target.read_text('utf-8-sig'))
    layout["shapes"]["ParadeBody"]=panel(costume_tree("ParadeBody"),-.77,1.18,.50,.37,clearance=.006)
    target.write_text(json.dumps(layout,separators=(',',':')),encoding='utf8')
    print('Closed costume bib fitted on both flanks.')
    raise SystemExit
shapes={}
for name,xc,zc,w,h in [('Horse',-.265,1.335,.49,.335),('Limo',.288,1.335,.49,.335),
                       ('Pony',-.172,.920,.346,.235)]:
    shapes[name]=cover_gait(name,panel(horse_tree(name),xc,zc,w,h,clearance=0))
for name,xc,zc,w,h in [('EquinePad',-.08,-.19,.54,.288),('ParadeBody',-.77,1.18,.50,.37),
                       ('DrumBody',-.10,1.04,.55,.40)]:
    shapes[name]=panel(costume_tree(name),xc,zc,w,h,clearance=.006 if name=='ParadeBody' else .012)
(root/'Content/Data/saddle_cloths.json').write_text(json.dumps(
    {'across':across,'down':down,'shapes':shapes},separators=(',',':')),encoding='utf8')
print('SEWN_CLOTH', len(shapes),len(next(iter(shapes.values()))),'points per set',flush=True)
