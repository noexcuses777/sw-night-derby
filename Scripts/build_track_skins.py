"""Blender 3.3. Build weighted corrective joints and curved-edge subdivisions on the shared riding rigs."""
import json
import math
from pathlib import Path
import bmesh
import bpy
from mathutils import Matrix, Vector

root = Path(__file__).resolve().parents[1]
out = root / "ArtSource/TrackSkins"
out.mkdir(exist_ok=True)
report = {}

def key(p):
    return tuple(round(x, 5) for x in p)

def refine(obj, limit):
    # Match shading normals at coincident UV seams before projecting edge
    # midpoints onto the endpoint tangent planes. Boundaries keep their UVs.
    mesh = obj.data
    normals = {}
    for v in mesh.vertices:
        k = key(v.co)
        normals[k] = normals.get(k, Vector((0, 0, 0))) + v.normal
    offsets = {}
    for edge in mesh.edges:
        p, q = (mesh.vertices[i].co for i in edge.vertices)
        n, m = normals[key(p)].normalized(), normals[key(q)].normalized()
        mid = (p + q) / 2
        if n.dot(m) > .48:
            delta = (q-p)
            bend = (m*delta.dot(m) - n*delta.dot(n)) / 8
            offsets[key(mid)] = bend.normalized() * min(limit, bend.length)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.subdivide_edges(bm, edges=list(bm.edges), cuts=1, use_grid_fill=True)
    for v in bm.verts:
        if key(v.co) in offsets:
            v.co += offsets[key(v.co)]
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()

def build(label, parts, sites):
    bpy.ops.wm.open_mainfile(filepath=str(root/"ArtSource/RigLab/RigLab.blend"))
    rig = bpy.data.objects[label+"Rig"]
    rig.animation_data.action = None
    original = len(rig.data.bones)
    base_parts = [bpy.data.objects[name] for name in parts]
    old_vertices = sum(len(o.data.vertices) for o in base_parts)
    for obj in base_parts:
        refine(obj, .009 if label == "Horse" else .004)
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    for name, radius in sites:
        source = rig.data.edit_bones[name]
        helper = rig.data.edit_bones.new("Flex_"+name)
        helper.parent = source.parent
        helper.head, helper.tail, helper.roll = source.head.copy(), source.tail.copy(), source.roll
    bpy.ops.object.mode_set(mode="OBJECT")
    counts = {}
    for name, radius in sites:
        bone = rig.data.bones[name]
        helper = rig.pose.bones["Flex_"+name]
        constraint = helper.constraints.new("COPY_ROTATION")
        constraint.target, constraint.subtarget = rig, name
        constraint.owner_space = constraint.target_space = "LOCAL"
        constraint.influence = .5
        count = 0
        for obj in base_parts:
            groups = [obj.vertex_groups.get(b) for b in (name, bone.parent.name)]
            index = {g.index: g for g in groups if g}
            target = obj.vertex_groups.new(name=helper.name)
            transform = rig.matrix_world.inverted_safe() @ obj.matrix_world
            for v in obj.data.vertices:
                t = max(0., 1.-(transform @ v.co-bone.head_local).length/radius)
                if t <= 0: continue
                share = .62*t*t*(3.-2.*t)
                weights = [(index[g.group], g.weight) for g in v.groups if g.group in index]
                w = sum(value for _, value in weights)*share
                if w < .003: continue
                for group, value in weights:
                    group.add([v.index], value*(1.-share), "REPLACE")
                target.add([v.index], w, "REPLACE")
                count += 1
        if count < 2: raise ValueError((name, count))
        counts[name] = count
    scene = bpy.context.scene
    for obj in rig.children:
        if obj.type == "MESH": obj.select_set(True)
    for clip in ("", "Gallop", "Idle"):
        action = bpy.data.actions.get(label+clip) if clip else None
        rig.animation_data.action = action
        for bone in rig.pose.bones: bone.matrix_basis = Matrix.Identity(4)
        scene.frame_start = 0
        scene.frame_end = round(action.frame_range.y) if action else 1
        scene.frame_set(0)
        bpy.ops.export_scene.fbx(filepath=str(out/("Track"+label+clip+".fbx")), use_selection=True,
            axis_forward="-Y",axis_up="Z",apply_unit_scale=True,apply_scale_options="FBX_SCALE_UNITS",
            add_leaf_bones=False,mesh_smooth_type="FACE",bake_anim=bool(action),bake_anim_use_all_actions=False,
            bake_anim_use_nla_strips=False,bake_anim_step=.25,bake_anim_simplify_factor=0,path_mode="RELATIVE")
    report[label] = dict(original_bones=original, bones=len(rig.data.bones), weighted_vertices=counts,
        original_surface_vertices=old_vertices, surface_vertices=sum(len(o.data.vertices) for o in base_parts))

build("Horse", ["Tessalian_horse"], [(joint+"_"+side,rad) for side in "LR" for joint,rad in
      (("Horse_Hand",.14),("Horse_Foot",.14),("Horse_Forearm",.19),("Horse_Shin",.17))])
build("Rider", ["m_tunic_short","dude_head"], [(joint+"_"+side,rad) for side in "LR" for joint,rad in
      (("forearm",.14),("leg",.16),("arm",.14))])
(out/"deformation.json").write_text(json.dumps(report,indent=2),encoding="utf8")
print(report,flush=True)
