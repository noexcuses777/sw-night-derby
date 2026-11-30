"""Run in Blender 3.3 in background. Recheck seated breeches against both actual FBXs."""
from pathlib import Path
import struct
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

root = Path(__file__).resolve().parents[1]
data = (root/"Content/Data/twin_saddles.bin").read_bytes()
assert len(data) == 114052 and data[:4] == b"TS01"

def open_rig(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(path))
    return next(o for o in bpy.data.objects if o.type=="ARMATURE")

def phase(rig,f):
    a,b=rig.animation_data.action.frame_range
    t=a+(b-a)*(f%1)
    bpy.context.scene.frame_set(int(t),subframe=t-int(t))

def tree(name):
    o=bpy.data.objects[name].evaluated_get(bpy.context.evaluated_depsgraph_get())
    return BVHTree.FromPolygons([o.matrix_world@v.co*100 for v in o.data.vertices],
                                [tuple(p.vertices) for p in o.data.polygons])

def joint(rig,name):
    return rig.matrix_world@rig.pose.bones[name].matrix.translation*100

for clip,motion in enumerate(("Idle","Gallop")):
    rider=open_rig(root/f"ArtSource/RigLab/Rider{motion}.fbx")
    poses=[]
    for f in range(48):
        both=[]
        for rear in (0,1):
            phase(rider,f/48+rear*(.045 if clip else .27))
            hip=joint(rider,"hip")
            knee=joint(rider,"leg_L")
            thighs=joint(rider,"thigh_L")
            surface=tree("m_tunic_short")
            fabric=surface.ray_cast(Vector((hip.x,0,75)),Vector((0,0,1)),200)[0]
            assert fabric is not None
            both.append((hip,knee,thighs,fabric.z))
        poses.append(both)
    rig=open_rig(root/f"ArtSource/FestivalHorses/Limo{motion}.fbx")
    for rear in (0,1):
        gaps=[];old=[];outside=[]
        for f in range(48):
            phase(rig,f/48)
            cx,_,top=struct.unpack_from("<hhh",data,4+((clip*48+f)*198+rear*99+49)*6)
            cx*=.1;top*=.1
            hip,knee,thigh,fabric_z=poses[f][rear]
            clear=(10.4+min(1.5,max(-1.5,(hip.z-159)*.22))) if clip else 12.8
            offset=Vector((cx,0,top+.92*clear))-.92*hip
            gaps.append(offset.z+.92*fabric_z-top)
            old_z=(joint(rig,"Horse_Spine").z+20 if rear else 145)-149*.92+.92*fabric_z
            old.append(old_z-top)
            coat=tree("Tessalian_horse")
            half=offset+(.55*thigh+.45*knee)*.92
            p=coat.ray_cast(Vector((half.x,100,half.z)),Vector((0,-1,0)),100)[0]
            outside.append(half.y-p.y if p else half.y)
        print("TWIN_FIT",motion,("rear" if rear else "front"),"old breeches/cover cm",
              round(min(old),2),round(max(old),2),"new",round(min(gaps),2),round(max(gaps),2),
              "thigh centre vs flank",round(min(outside),2),round(max(outside),2),flush=True)
        assert min(gaps)>-1.8 and max(gaps)<4.5
