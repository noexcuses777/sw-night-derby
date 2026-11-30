"""Open the editable coat study and check a clean FBX reimport at five gallop phases."""
import json
from pathlib import Path
import bpy
from mathutils.kdtree import KDTree

root=Path(__file__).resolve().parents[1]/'ArtSource/HorseCoatStudy'
names=('CandidateBody','CandidateMane','CandidateTail','Sphere','Sphere.002')
phases=(0,1,4,8,12)
def sample(frame):
 sc=bpy.context.scene
 sc.frame_set(int(frame),subframe=frame-int(frame))
 deps=bpy.context.evaluated_depsgraph_get()
 result={}
 for name in names:
  o=bpy.data.objects[name].evaluated_get(deps)
  result[name]=[o.matrix_world@v.co for v in o.data.vertices]
 return result
def check_distance(points,reference):
 tree=KDTree(len(reference))
 for i,v in enumerate(reference):tree.insert(v,i)
 tree.balance()
 return max(tree.find(v)[2] for v in points)
bpy.ops.wm.open_mainfile(filepath=str(root/'CoatStudy.blend'),load_ui=False,use_scripts=False)
reference={f:sample(f) for f in phases}
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=str(root/'CoatStudyGallop.fbx'),use_anim=True)
arm=next(o for o in bpy.context.scene.objects if o.type=='ARMATURE')
start,end=arm.animation_data.action.frame_range[:]
bones=arm.data.bones
assert len(bones)==20 and len([b for b in bones if b.parent is None])==1
assert abs(end-start-14)<.001
errors={name:0 for name in names}
for f in phases:
 pose=sample(start+f)
 for name in names:
  errors[name]=max(errors[name],check_distance(reference[f][name],pose[name]),check_distance(pose[name],reference[f][name]))
textures={}
for n in names:
 o=bpy.data.objects[n];assert o.data.uv_layers.active and o.find_armature() is not None
 for m in o.data.materials:
  if m.use_nodes:
   for node in m.node_tree.nodes:
    if node.type=='TEX_IMAGE' and node.image:
     im=node.image;textures[im.name]=dict(width=im.size[0],height=im.size[1],packed=bool(im.packed_file))
assert len(textures)>=5 and all(row['width']>0 and row['height']>0 for row in textures.values())
assert max(errors.values())<.015,errors
report=dict(application=bpy.app.version_string,action=arm.animation_data.action.name,frame_range=[start,end],sampled_frames=phases,
            mesh_count=len(names),bone_count=len(bones),root_bones=[b.name for b in bones if b.parent is None],
            max_bidirectional_nearest_vertex_error_m=errors,reimported_textures=textures)
(root/'fbx-check.json').write_text(json.dumps(report,indent=2),encoding='utf8')
print('REIMPORT',report)
