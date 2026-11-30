"""Intersect pre-hand-IK FBX skin with the authored shell at fractional action frames."""
import json
from pathlib import Path

import bpy
import numpy as np
from mathutils.bvhtree import BVHTree


project = Path(__file__).resolve().parents[1]
art = project / "ArtSource/DuetHorse"


def ease(a, b, value):
    u = np.clip((value-a)/(b-a), 0., 1.)
    return u*u*(3.-2.*u)


def window(a, b, c, d, t):
    return ease(a, b, t)*(1.-ease(c, d, t))


def rotation(pitch, yaw, roll):
    sp, sy, sr = np.sin(np.radians([pitch, yaw, roll]))
    cp, cy, cr = np.cos(np.radians([pitch, yaw, roll]))
    return np.array([[cp*cy, sr*sp*cy-cr*sy, -cr*sp*cy-sr*sy],
                     [cp*sy, sr*sp*sy+cr*cy, cy*sr-cr*sp*sy],
                     [sp, -sr*cp, cr*cp]])


def faces(name):
    data = json.loads((art/(name+".json")).read_text("utf8"))
    return [(data["materials"][face[0]], np.array(face[1:])[:,:3]) for face in data["faces"]]


def shell_pose(t, rear, shape, stuffed_rider):
    # Shell directions and dimensions are in UE mesh space, expressed in metres.
    progress = .047+.953*t if rear else t
    spread = window(.16,.37,.68,.88,progress)
    down = window(.15,.37,.67,.89,t)
    tilt = down-.105*window(.365,.425,.425,.51,t)
    toss = window(.155,.283,.29,.408,t)
    bounce = window(.341,.408,.412,.48,t)
    pitch = -141.*window(.149,.300,.312,.46,t)-28.*down+12.*bounce if rear else -12.*tilt-73.*toss+15.*bounce
    bank = -110.*tilt+19.*toss+10.*bounce if rear else 86.*tilt+19.*toss-12.*bounce
    rot = rotation(pitch, (-15. if rear else 11.)*spread, bank)
    pivot = np.array([-.59 if rear else .50, 0., 1.05])
    at = pivot-rot@pivot
    clear = window(.052 if rear else .085,.164 if rear else .19,.790,.875,t)
    at[0] += (-.29 if rear else .73)*spread+(-.39 if rear else .34)*toss+(-.68 if rear else .68)*clear
    if rear:
        at[0] -= .26*window(.085,.145,.408,.50,t)+.12*window(.778,.806,.824,.861,t)
    at[1] += (-.10 if rear else .03)*spread+(.90 if rear else .08)*down
    lowest = (shape@rot[2]).min()+at[2]
    if rear:
        belt = np.array([-.40,0.,1.94])
        flex = rotation(-24.*toss+14.*bounce,0,15.*toss-8.*bounce)
        lowest = min(lowest,(((stuffed_rider-belt)@flex.T+belt)@rot[2]).min()+at[2])
    correction = window(.095,.37,.68,.89,t)*(.0055-lowest)
    at[2] += correction+max(0.,.0055-lowest-correction)+(.51 if rear else .07)*toss+(.10 if rear else .03)*bounce
    return at,rot


def inspect(role):
    rear = role == "Rear"
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(art/f"Duet{role}Fall.fbx"))
    rig = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    bodies = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    surfaces = faces("Duet"+role)
    hull = [points for name,points in surfaces if name in ("GalleryBrown","GalleryOchre")
            and points[:,0].min()>=-1.22 and points[:,0].max()<=1.04 and points[:,2].max()<1.97]
    ends = np.cumsum([0]+[len(points) for points in hull])
    shell = BVHTree.FromPolygons(np.vstack(hull),[list(range(a,b)) for a,b in zip(ends,ends[1:])])
    shape = np.vstack([points for _,points in surfaces])
    pilot = np.vstack([points for part in ("DuetPilot","DuetPilotHead") for _,points in faces(part)]) if rear else None
    start,end = rig.animation_data.action.frame_range
    intersections = []
    for phase in np.linspace(.12,.90,240):
        at,rot = shell_pose(phase,rear,shape,pilot)
        frame = start+(end-start)*phase
        bpy.context.scene.frame_set(int(frame),subframe=float(frame%1.))
        for body in bodies:
            skin = body.evaluated_get(bpy.context.evaluated_depsgraph_get())
            coords = np.empty(len(skin.data.vertices)*3,np.float32)
            skin.data.vertices.foreach_get("co",coords)
            transform = np.asarray(skin.matrix_world)
            world = coords.reshape(-1,3)@transform[:3,:3].T+transform[:3,3]
            world[:,1] *= -1
            world[:,0] += (-.59 if rear else .50)+(.18 if rear else -.24)*window(.115,.213,.245,.365,phase)
            mesh = BVHTree.FromPolygons((world-at)@rot,[list(face.vertices) for face in skin.data.polygons])
            hits = shell.overlap(mesh)
            if hits:
                intersections.append({"phase":round(float(phase),4),"skin":body.name,"triangles":len(hits)})
    return {"sampled_poses":240,"start_phase":.12,"end_phase":.90,"intersections":intersections}


report = {role:inspect(role) for role in ("Front","Rear")}
(project/"Saved/Workshop/duet-fall-shell.json").write_text(json.dumps(report,indent=2)+"\n","utf8")
print(report,flush=True)
assert not any(role["intersections"] for role in report.values()),report
