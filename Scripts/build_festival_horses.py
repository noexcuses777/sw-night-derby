"""Author three independently weighted conformation variants and a real stallion-head mask."""
import math
import json
import sys
from pathlib import Path
import bpy
import numpy as np
from mathutils import Matrix,Vector

root=Path(__file__).resolve().parents[1]
source=root/"ArtSource/RigLab"
out=root/"ArtSource/FestivalHorses"
out.mkdir(exist_ok=True)
base=source/"RigLab.blend"
def open_original():
    bpy.ops.wm.open_mainfile(filepath=str(base))
    rig=bpy.data.objects["HorseRig"]
    return rig,[m for m in rig.children if m.type=="MESH"]

def export(name,rig,objects,action=None):
    scene=bpy.context.scene
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active=rig
    rig.select_set(True)
    for obj in objects:obj.select_set(True)
    rig.animation_data.action=action
    for b in rig.pose.bones:b.matrix_basis=Matrix.Identity(4)
    scene.frame_end=round(action.frame_range.y) if action else 1;scene.frame_start=0;scene.frame_set(0)
    bpy.ops.export_scene.fbx(filepath=str(out/(name+".fbx")),use_selection=True,axis_forward="-Y",axis_up="Z",
        apply_unit_scale=True,apply_scale_options="FBX_SCALE_UNITS",add_leaf_bones=False,bake_anim=bool(action),
        bake_anim_use_all_actions=False,bake_anim_use_nla_strips=False,bake_anim_step=.5,bake_anim_simplify_factor=0,
        mesh_smooth_type="FACE",path_mode="RELATIVE")

def clamp(a):return max(0.,min(1.,a))
def smooth(a):
    a=clamp(a);return a*a*(3-2*a)

def pony_shape(v):
    # A single continuous map keeps duplicate vertices at weight seams together.
    # Exaggerate the muzzle and forehead, keeping all four narrow cannons uniform.
    head=smooth((v.x-.62)/.49)*smooth((v.z-1.30)/.40)
    chest=(1.-smooth(abs(v.x-.02)/.78))*smooth((v.z-.65)/.36)
    return v*.69+head*.22*(v-Vector((.81,0,1.40)))+Vector((0,.06*v.y*chest,0))

def variant(label):
    rig,objects=open_original();scene=bpy.context.scene
    rests={b.name:b.matrix_local.copy() for b in rig.data.bones}
    parents={b.name:b.parent.name if b.parent else None for b in rig.data.bones}
    shifts={}
    for n,rest in rests.items():
        x,y,z=rest.translation
        if n=="Root":shifts[n]=Vector((0,0,0));continue
        name=n.removeprefix("Mane_").removeprefix("Tail_")
        ishead=name in ("Horse_Head","Horse_ear_L","Horse_ear_R","PhotoNose")
        if label=="Limo":
            front=ishead or any(k in name for k in ("Neck","Arm","arm","shoulder","Hand","Hoof_")) and "back" not in name
            rear=any(k in name for k in ("Tail","Thigh","Shin","Femur","Leg","Foot","back"))
            val=.80 if front else -.81 if rear else -.81+1.61*smooth((x+.42)/1.02)
            shifts[n]=Vector((val,0,0))
        elif label=="Tower":
            mix=1. if ishead else .70 if name=="Horse_Neck_2" else .34 if name=="Horse_Neck_1" else 0.
            shifts[n]=Vector((.22*mix,0,1.24*mix))
        else:
            shifts[n]=pony_shape(rest.translation)-rest.translation
    samples={}
    for clip in ("Idle","Gallop"):
        act=bpy.data.actions["Horse"+clip];rig.animation_data.action=act;frames=[]
        for f in range(round(act.frame_range.y*2)+1):
            scene.frame_set(f//2,subframe=(f%2)*.5)
            frames.append({b.name:b.matrix.copy() for b in rig.pose.bones})
        samples[clip]=frames
    rig.animation_data.action=None
    for b in rig.pose.bones:b.matrix_basis=Matrix.Identity(4)
    if label=="Limo":
        for o in list(objects):
            if o.name in ("QuiltedPad","SaddleSeat"):
                rear=o.copy();rear.data=o.data.copy();rear.name="Rear"+o.name;scene.collection.objects.link(rear)
                objects.append(rear)
    for obj in objects:
        for v in obj.data.vertices:
            names=[(obj.vertex_groups[g.group].name,g.weight) for g in v.groups]
            total=sum(w for _,w in names)
            if not total:continue
            dr=sum((shifts.get(n,Vector((0,0,0)))*w for n,w in names),Vector((0,0,0)))/total
            if label=="Limo" and obj.name.endswith(("SaddleSeat","QuiltedPad")):
                dr=Vector((-.82 if obj.name.startswith("Rear") else .59,0,0))
            if label=="Pony":
                dr=pony_shape(v.co)-v.co
            v.co+=dr
    bpy.context.view_layer.objects.active=rig;rig.select_set(True);bpy.ops.object.mode_set(mode="EDIT")
    for b in rig.data.edit_bones:
        move=shifts[b.name];b.head+=move;b.tail+=move
    bpy.ops.object.mode_set(mode="OBJECT")
    newrests={b.name:b.matrix_local.copy() for b in rig.data.bones}
    export(label,rig,objects)
    for clip,frames in samples.items():
        act=bpy.data.actions.new(label+clip);act.use_fake_user=True;rig.animation_data.action=act;previous={}
        for i,old in enumerate(frames):
            adjusted={};deltas={}
            for b in rig.data.bones:
                n=b.name;par=parents[n];m=old[n].copy()
                if par:
                    rotation=old[par].to_3x3()@rests[par].to_3x3().inverted_safe()
                    diff=deltas[par]+rotation@(shifts[n]-shifts[par])
                else:diff=shifts[n]
                if label=="Pony":
                    settled=rests[n].translation
                    extra=pony_shape(settled)-settled*.69
                    diff=old[n].translation*(-.31)+(old[n].to_3x3()@rests[n].to_3x3().inverted_safe())@extra
                deltas[n]=diff;m.translation+=diff;adjusted[n]=m
                local=newrests[n].inverted_safe()@(newrests[par]@adjusted[par].inverted_safe() if par else Matrix.Identity(4))@m
                pb=rig.pose.bones[n];loc,rot,scale=local.decompose()
                if n in previous:rot.make_compatible(previous[n])
                previous[n]=rot.copy();pb.location=loc;pb.rotation_quaternion=rot;pb.scale=scale
                for prop in ("location","rotation_quaternion","scale"):pb.keyframe_insert(prop,frame=i*.5,group=n)
        for curve in act.fcurves:
            for point in curve.keyframe_points:point.interpolation="LINEAR"
        export(label+clip,rig,objects,act)
    rig.animation_data.action=act
    print("FESTIVAL_HORSE",label,flush=True)

def horse_head():
    rig,objects=open_original()
    verts=[];faces=[];uvs=[];slots=[];facemats=[]
    for obj in objects:
        if obj.name not in ("Tessalian_horse","Horse_mane_01","RacehorseOcularDetail","Noseband","BitRing_L","BitRing_R","Cheekpiece_L","Cheekpiece_R"):continue
        mesh=obj.data
        origin=len(verts)
        # The UE static FBX factory reads this dimensionless mesh in centimetres;
        # the skeletal factory applies its own metre conversion to the riding rigs.
        verts.extend([tuple((v.co-Vector((1.04,0,1.87)))*100.) for v in mesh.vertices])
        admissible=[]
        for v in mesh.vertices:
            w=sum(g.weight for g in v.groups if any(part in obj.vertex_groups[g.group].name for part in ("Horse_Head","Horse_ear")))
            admissible.append(w>.31)
        for poly in mesh.polygons:
            vi=tuple(poly.vertices)
            if obj.name in ("Tessalian_horse","Horse_mane_01") and not all(admissible[i] for i in vi):continue
            material=mesh.materials[poly.material_index]
            if material.name not in slots:slots.append(material.name)
            faces.append(tuple(origin+i for i in vi));facemats.append(slots.index(material.name))
            uv=mesh.uv_layers.active
            uvs.append([tuple(uv.data[i].uv) if uv else (0.,0.) for i in poly.loop_indices])
    mesh=bpy.data.meshes.new("TrunkHorseMask");mesh.from_pydata(verts,[],faces);mesh.update()
    for n in slots:mesh.materials.append(bpy.data.materials[n])
    uv=mesh.uv_layers.new(name="UVMap")
    for p,mi,coords in zip(mesh.polygons,facemats,uvs):
        p.material_index=mi;p.use_smooth=True
        for j,at in zip(p.loop_indices,coords):uv.data[j].uv=at
    obj=bpy.data.objects.new("TrunkHorseMask",mesh);bpy.context.scene.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT");obj.select_set(True);bpy.context.view_layer.objects.active=obj
    bpy.ops.export_scene.fbx(filepath=str(out/"TrunkHorseMask.fbx"),use_selection=True,axis_forward="-Y",axis_up="Z",
            apply_unit_scale=True,apply_scale_options="FBX_SCALE_UNITS",mesh_smooth_type="FACE",bake_anim=False)
    print("EQUINE_TRUNK_MASK",len(faces),slots,flush=True)

if __name__=="__main__":
    only=sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else []
    for name in ("Limo","Tower","Pony"):
        if not only or name in only:variant(name)
    if not only or "TrunkHorseMask" in only:horse_head()
