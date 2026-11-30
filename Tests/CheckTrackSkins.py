"""Reimport the distributed FBX gait clips in Blender and compare actual joint trajectories."""
from pathlib import Path
import json
import math
import bpy

root=Path(__file__).resolve().parents[1]
report={}
for label,tips in (("Horse",["PhotoNose","prop_saddle","Horse_Hoof_L","Horse_Hoof_R","Horse_Hoof_back_L","Horse_Hoof_back_R"]),
                   ("Rider",["CameraEye","hand_L","hand_R","foot_L","foot_R"])):
    for gait in ("Gallop","Idle"):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        rigs=[]
        for folder,name in (("RigLab",label),("TrackSkins","Track"+label)):
            before=set(bpy.data.objects)
            bpy.ops.import_scene.fbx(filepath=str(root/"ArtSource"/folder/(name+gait+".fbx")),use_image_search=False,anim_offset=0)
            rigs.append(next(o for o in set(bpy.data.objects)-before if o.type=="ARMATURE"))
        scene=bpy.context.scene
        extent=14 if gait=="Gallop" else 48
        peak={b.name:0. for b in rigs[1].pose.bones if b.name.startswith("Flex_")}
        err=0.
        for sample in range(4*extent+1):
            scene.frame_set(sample//4,subframe=(sample%4)/4.)
            for tip in tips:
                a,b=[rig.matrix_world @ rig.pose.bones[tip].head for rig in rigs]
                err=max(err,(a-b).length*100)
            for name in peak:
                angle=rigs[1].pose.bones[name].matrix_basis.to_quaternion().angle
                peak[name]=max(peak[name],math.degrees(min(angle,math.tau-angle)))
        if err>1. or (gait=="Gallop" and min(peak.values())<.8):raise ValueError((label,gait,err,peak))
        report[label+gait]=dict(samples=4*extent+1,max_original_joint_error_cm=err,peak_helper_angle_degrees=peak)
out=root/"Docs/SWNight15"
out.mkdir(parents=True,exist_ok=True)
(out/"RigMotion.json").write_text(json.dumps(report,indent=2),encoding="utf8")
print("TRACK_SKIN_GAITS_PASS",flush=True)
