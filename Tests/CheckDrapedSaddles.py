"""Independently ray-test finished running surfaces between the saved textile vertices."""
import math
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree


root = Path(__file__).resolve().parents[1]
payload = (root / 'Content/Data/animal_saddles.bin').read_bytes()
assert payload[:4] == b'SDC1'
bank = np.frombuffer(payload[4:], '<i2').reshape(3, 2, 64, 330, 3) * .001


def body_surface(skins):
    vertices, polygons = [], []
    graph = bpy.context.evaluated_depsgraph_get()
    for skin in skins:
        obj = skin.evaluated_get(graph)
        start = len(vertices)
        for vertex in obj.data.vertices:
            p = obj.matrix_world @ vertex.co
            vertices.append((p.x, -p.y, p.z))
        polygons.extend(tuple(start + i for i in p.vertices) for p in obj.data.polygons)
    return BVHTree.FromPolygons(vertices, polygons)


def sample_centres(cloth, body):
    for side, direction in enumerate((-1, 1)):
        for row in range(10):
            for col in range(14):
                a = side * 165 + row * 15 + col
                faces = ((a, a + 16, a + 1), (a, a + 15, a + 16))
                for offset, triangle in enumerate(faces, 1):
                    angle = (row + offset / 3) / 10 * 1.77 + .012
                    radial = Vector((0, direction * math.sin(angle), math.cos(angle)))
                    centre = Vector(cloth[list(triangle)].mean(axis=0))
                    hit = body.ray_cast(centre + radial * .15, -radial, .6)[0]
                    assert hit is not None, (row, col, side)
                    yield (centre - hit).dot(radial) * 100


for species_id, species in enumerate(('Bell', 'Tempo', 'Tuba')):
    for clip_id, clip in enumerate(('Idle', 'Run')):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=str(root / f'ArtSource/EventField/{species}{clip}.fbx'))
        rig = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
        meshes = [o for o in bpy.data.objects if o.type == 'MESH']
        first, last = rig.animation_data.action.frame_range
        gaps = []
        for phase in range(0, 64, 8):
            frame = first + (last - first) * phase / 64
            bpy.context.scene.frame_set(int(frame), subframe=frame % 1)
            gaps.extend(sample_centres(bank[species_id, clip_id, phase], body_surface(meshes)))
        print('DRAPED_FIT', species, clip, len(gaps), 'min/p05/p50/p95 cm',
              np.round(np.percentile(gaps, [0, 5, 50, 95]), 2), flush=True)
        assert len(gaps) == 4480 and min(gaps) >= .60 and np.median(gaps) < 1.75
