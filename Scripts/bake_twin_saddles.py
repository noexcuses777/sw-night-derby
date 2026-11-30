"""Fit the two leather seat covers to the actual Limo geometry over both gaits."""
from pathlib import Path
import struct
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

root = Path(__file__).resolve().parents[1]
columns, rows, samples = 11, 9, 48
packed = bytearray(b"TS01")
for motion in ("Idle", "Gallop"):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(root / f"ArtSource/FestivalHorses/Limo{motion}.fbx"))
    rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    first, last = rig.animation_data.action.frame_range
    ranges = [[], []]
    for frame in range(samples):
        moment = first + (last - first) * frame / samples
        bpy.context.scene.frame_set(int(moment), subframe=moment-int(moment))
        graph = bpy.context.evaluated_depsgraph_get()
        trees = {}
        for name in ("Tessalian_horse", "SaddleSeat", "RearSaddleSeat", "QuiltedPad", "RearQuiltedPad"):
            obj = bpy.data.objects[name].evaluated_get(graph)
            points = [obj.matrix_world @ v.co * 100 for v in obj.data.vertices]
            trees[name] = BVHTree.FromPolygons(points, [tuple(p.vertices) for p in obj.data.polygons])
            if name.endswith("SaddleSeat"):
                trees[name + "X"] = (min(p.x for p in points)+max(p.x for p in points))*.5
        for rear, prefix in enumerate(("", "Rear")):
            cx = trees[prefix + "SaddleSeatX"]
            surfaces = [trees[n] for n in ("Tessalian_horse", prefix+"SaddleSeat",prefix+"QuiltedPad")]
            for j in range(rows):
                v = 2*j/(rows-1)-1
                for i in range(columns):
                    u = 2*i/(columns-1)-1
                    x = cx+u*(31-4*v*v)
                    y = v*(27-7*u*u)
                    ray = Vector((x,y,360))
                    hits = [tree.ray_cast(ray, Vector((0,0,-1)), 360)[0] for tree in surfaces]
                    heights = [p.z for p in hits if p is not None]
                    if not heights:
                        raise RuntimeError(f"Unseated patch {motion} {frame} {rear} {i} {j}")
                    z = max(heights)+1.25+1.45*u**4
                    if i==columns//2 and j==rows//2:
                        ranges[rear].append(z)
                    packed.extend(struct.pack("<hhh",*(round(c*10) for c in (x,-y,z))))
    print("SADDLE_HEIGHT_CM", motion, [(round(min(h),1),round(max(h),1)) for h in ranges],flush=True)
(root/"Content/Data/twin_saddles.bin").write_bytes(packed)
