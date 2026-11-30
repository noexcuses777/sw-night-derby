"""Bake narrow, animated seat-region signed distances from the six authored FBX skins."""
from pathlib import Path
import struct
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

root=Path(__file__).resolve().parents[1]
out=root/'Content/Data/mount_clearance.bin'
# Coordinates in model centimetres. Left/right are fitted separately.
shapes=[
    ('TrackSkins/TrackHorse','Tessalian_horse','Gallop',-12),
    ('FestivalHorses/Tower','Tessalian_horse','Gallop',-12),
    ('FestivalHorses/Pony','Tessalian_horse','Gallop',-8),
    ('EventField/Bell',None,'Run',-17),
    ('EventField/Tempo',None,'Run',-8),
    ('EventField/Tuba',None,'Run',-27),
]
N=20
XS=tuple(range(-70,71,10)); YS=tuple(range(-75,76,6)); ZS=tuple(range(-78,31,6))
buf=bytearray(b'MNT1'+struct.pack('<5I',len(shapes),N,len(XS),len(YS),len(ZS)))
for name,body,run,cx in shapes:
    for motion in ('Idle',run):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=str(root/'ArtSource'/(name+motion+'.fbx')))
        rig=next(o for o in bpy.data.objects if o.type=='ARMATURE')
        skin=bpy.data.objects[body] if body else next(o for o in rig.children if o.type=='MESH')
        act=rig.animation_data.action
        first,last=act.frame_range
        for phase in range(N):
            key=first+(last-first)*phase/N
            bpy.context.scene.frame_set(int(key),subframe=key-int(key))
            ob=skin.evaluated_get(bpy.context.evaluated_depsgraph_get());mt=ob.matrix_world
            points=[mt@v.co*100. for v in ob.data.vertices]
            tree=BVHTree.FromPolygons(points,[tuple(f.vertices) for f in ob.data.polygons])
            top=tree.ray_cast(Vector((cx,0,420)),Vector((0,0,-1)),600)[0]
            if top is None:raise ValueError(name)
            buf.extend(struct.pack('<f',top.z))
            slab=bytearray()
            for z in ZS:
                for y in YS:
                    for x in XS:
                        q=Vector((cx+x,-y,top.z+z))
                        hit,normal,_,d=tree.find_nearest(q)
                        inside=(q-hit).dot(normal)<0
                        v=round(d*(-2. if inside else 2.))
                        slab.append(min(127,max(-127,v))+128)
            buf.extend(slab)
        print('SEAT_VOLUME', name, motion, flush=True)
out.write_bytes(buf)
print('WROTE',out,len(buf))
