"""Isolated CPU Cycles comparison on the shipping candidate's actual mesh and UV."""
from pathlib import Path
import bpy
from mathutils import Vector

out = Path(__file__).resolve().parent
body = bpy.data.objects["Tessalian_horse"]
for item in bpy.context.scene.objects:
    if item != body and item.type == "MESH":
        item.hide_render = True
for obj in bpy.context.scene.objects:
    if obj.type == "ARMATURE":
        obj.data.pose_position="REST"
sc = bpy.context.scene
world = bpy.data.worlds.new("Neutral studio")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value=(.26,.29,.32,1.)
world.node_tree.nodes["Background"].inputs[1].default_value=.55
sc.world = world


def area(name, pos, target, watts, size):
    light = bpy.data.lights.new(name,"AREA")
    obj = bpy.data.objects.new(name,light)
    sc.collection.objects.link(obj)
    obj.location=pos
    obj.rotation_euler=(Vector(target)-obj.location).to_track_quat("-Z","Y").to_euler()
    light.energy=watts
    light.shape='DISK'
    light.size=size


area("Forward soft key",(2.8,-1.2,3.4),(.4,0,1.3),160,1.25)
area("Back rim",(-1.3,.2,2.9),(0,0,1.2),110,1.5)
area("Lateral fill",(.1,-3.5,1.9),(.2,0,1.3),45,2.8)
cam = bpy.data.cameras.new("Actual body comparison")
o = bpy.data.objects.new("Camera",cam)
sc.collection.objects.link(o)
sc.camera=o
sc.render.engine="CYCLES"
sc.cycles.device="CPU"
sc.cycles.samples=48
sc.cycles.seed=182
sc.cycles.use_denoising=False
sc.cycles.max_bounces=2
sc.render.resolution_x,sc.render.resolution_y=800,448
sc.render.resolution_percentage=100
sc.render.image_settings.file_format='PNG'
sc.view_settings.view_transform='Filmic'
cam.type="ORTHO"
material=body.data.materials[0]
material.use_nodes=True
tree=material.node_tree
bs=next(n for n in tree.nodes if n.type=="BSDF_PRINCIPLED")
nm=next(n for n in tree.nodes if n.type=="NORMAL_MAP")
original=nm.inputs["Color"].links[0].from_socket
rough=tree.nodes.new("ShaderNodeTexImage")
normal=tree.nodes.new("ShaderNodeTexImage")
for n,file in [(rough,"CoatMicroRoughness.png"),(normal,"CoatMicroNormal_GL.png")]:
    n.image=bpy.data.images.load(str(out/file))
    n.image.colorspace_settings.name="Non-Color"
for label,target,view,span in [
        ("Shoulder",(0.53,-.14,1.42),(.30,-2.65,.44),.72),
        ("Horse",(.35,0,1.13),(.25,-4.1,.36),4.25)]:
    cam.ortho_scale=span
    o.location=Vector(target)+Vector(view)
    o.rotation_euler=(Vector(target)-o.location).to_track_quat("-Z","Y").to_euler()
    for name in ("Original","Candidate"):
        if name=="Original":
            tree.links.new(original,nm.inputs["Color"])
            for link in list(bs.inputs["Roughness"].links):
                tree.links.remove(link)
            bs.inputs["Roughness"].default_value=.82
        else:
            tree.links.new(normal.outputs["Color"],nm.inputs["Color"])
            tree.links.new(rough.outputs["Color"],bs.inputs["Roughness"])
        sc.render.filepath=str(out/(label+name+".png"))
        bpy.ops.render.render(write_still=True)
