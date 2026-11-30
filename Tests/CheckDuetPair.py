"""Validate separation of both wearers at the same race time, including boot tips."""
import json
from pathlib import Path

import bpy
import numpy as np
from mathutils.bvhtree import BVHTree

root = Path(__file__).resolve().parents[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
performers = []
for role in ("Front","Rear"):
    previous = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(root/f"ArtSource/DuetHorse/Duet{role}Fall.fbx"))
    imported = set(bpy.data.objects)-previous
    rig = next(obj for obj in imported if obj.type=="ARMATURE")
    actors = sorted((obj for obj in imported if obj.type=="MESH"),key=lambda obj:obj.name)
    performers.append((rig,actors))


def open_seam(t):
    def ease(value):
        u = min(1.,max(0.,value))
        return u*u*(3.-2.*u)
    return ease((t-.115)/(.213-.115))*(1.-ease((t-.245)/(.365-.245)))


def evaluate(rig, skins, rear, alpha):
    phase = (alpha-.047)/.953 if rear else alpha
    start,end = rig.animation_data.action.frame_range
    frame = start+phase*(end-start)
    bpy.context.scene.frame_set(int(frame),subframe=float(frame%1.))
    patches = []
    for obj in skins:
        skin = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
        points = np.empty(len(skin.data.vertices)*3,np.float32)
        skin.data.vertices.foreach_get("co",points)
        local = np.asarray(skin.matrix_world)
        xyz = points.reshape(-1,3)@local[:3,:3].T+local[:3,3]
        xyz[:,0] += (-.59 if rear else .50)+(.18 if rear else -.24)*open_seam(phase)
        mesh = BVHTree.FromPolygons(xyz,[list(p.vertices) for p in skin.data.polygons])
        patches.append((obj.name,mesh))
    return patches


overlaps = []
for alpha in np.linspace(.16,.89,180):
    front,rear = [evaluate(rig,skins,index==1,alpha) for index,(rig,skins) in enumerate(performers)]
    for name_a,a in front:
        for name_b,b in rear:
            count = len(a.overlap(b))
            if count:
                overlaps.append({"phase":round(float(alpha),4),"front":name_a,"rear":name_b,"hits":count})
report = {"samples":180,"start":.16,"end":.89,"intersections":overlaps}
(root/"Saved/Workshop/duet-pair.json").write_text(json.dumps(report,indent=2)+"\n","utf8")
print("Paired wearable costume contacts",report,flush=True)
assert not overlaps,report
