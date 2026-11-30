"""Sample contact triangles on the shipped Tower FBX in its reference pose (Blender)."""
from pathlib import Path
from collections import defaultdict
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.interpolate import poly_3d_calc

root = Path(__file__).resolve().parents[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=str(root / 'ArtSource/FestivalHorses/Tower.fbx'))
body = bpy.data.objects['Tessalian_horse']
points = [body.matrix_world @ v.co * 100 for v in body.data.vertices]
body.data.calc_loop_triangles()
triangles = [tuple(t.vertices) for t in body.data.loop_triangles]
tree = BVHTree.FromPolygons(points, triangles, all_triangles=True)
names, influences, stations = [], [], []

def cast(origin, direction):
    hit, _, tri, _ = tree.ray_cast(Vector(origin), Vector(direction))
    if hit is None:
        raise RuntimeError(('Surface not reached', origin, direction))
    return hit, triangles[tri]

def anchor(origin, direction):
    hit, ids = cast(origin, direction)
    # A barycentric combination of skinned triangle vertices can be grouped
    # per bone. Store the weighted centroid and influence of each bone.
    corners = poly_3d_calc([points[i] for i in ids], hit)
    positions, weights = defaultdict(lambda: Vector((0,0,0))), defaultdict(float)
    for i, corner in zip(ids, corners):
        vertex = body.data.vertices[i]
        total = sum(g.weight for g in vertex.groups)
        for group in vertex.groups:
            name = body.vertex_groups[group.group].name
            w = group.weight * corner / total
            if w > 1.e-7:
                positions[name] += w * points[i]
                weights[name] += w
    start = len(influences)
    for name in sorted(weights):
        if name not in names:
            names.append(name)
        w = weights[name]
        x,y,z = positions[name] / w
        influences.append(f'{{{names.index(name)},{w:.8f}f,{x:.5f}f,{-y:.5f}f,{z:.5f}f}}')
    return f'{{{start},{len(influences)-start}}}'

# Saddle-to-poll distance stations are spaced more closely where the neck steepens.
for x in (-12,6,23,38,50,57,63,69,75,81,87,93,99,105,111,117):
    ray=(x,0,400)
    crest=cast(ray,(0,0,-1))[0].z
    row=[anchor(ray,(0,0,-1))]
    for depth in (8,38):
        for side in (1,-1):
            row.append(anchor((x,side*100,crest-depth),(0,-side,0)))
    stations.append(f'{{ {x}, '+', '.join(row)+' }')
data = ('// Generated from the actual Tower triangles by Scripts/bake_tower_contacts.py.\n'
        'static const FName TowerBones[] = {'+', '.join(f'TEXT("{n}")' for n in names)+'};\n'
        'static constexpr FSkinInfluence Influences[] = {\n'+',\n'.join(influences)+'\n};\n'
        'static constexpr FSurfaceStation Stations[] = {\n'+',\n'.join(stations)+'\n};\n')
(root/'Source/OddDerby/TowerSurface.inl').write_text(data,encoding='utf-8')
print(f'Tower contacts: {len(stations)} stations x 5, {len(names)} bones, {len(influences)} influences')
