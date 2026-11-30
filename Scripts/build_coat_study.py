"""Fit the 0 A.D. native gallop to the existing 19-bone CC0 OpenGameArt horse."""
from pathlib import Path
from math import pi,atan2,cos,sin
import bpy, math, json, sys
from mathutils import Matrix,Vector,Quaternion
project=Path(__file__).resolve().parents[1]
work=project/'ArtSource/HorseCoatStudy';work.mkdir(parents=True,exist_ok=True)
target=project/'ArtSource/HeroCandidate/RiggedHorse.blend'
donor=project/'ArtSource/RigLab/RigLab.blend'
bpy.ops.wm.open_mainfile(filepath=str(target), load_ui=False, use_scripts=False)
if bpy.context.mode != 'OBJECT': bpy.ops.object.mode_set(mode='OBJECT')
sc=bpy.context.scene;rig=bpy.data.objects["Armature"]; body=bpy.data.objects["Plane"]
meshes=[o for o in sc.objects if o.type=="MESH"]
old={o:o.matrix_world.copy() for o in meshes+[rig]}
M=Matrix.Translation((.215,0,1.028))@Matrix.Scale(.205,4)@Matrix.Rotation(pi/2,4,'Z')
for o in meshes:
 o.parent=None;o.matrix_world=Matrix.Identity(4);o.data.transform(M@old[o]);o.data.update()
rig.data.transform(M@old[rig]);rig.matrix_world=Matrix.Identity(4);rig.name="CandidateHorseRig"
for p in rig.pose.bones:p.matrix_basis=Matrix.Identity(4)
# Give the four originally independent body chains a common FBX skeleton root.
bpy.context.view_layer.objects.active=rig;rig.select_set(True);bpy.ops.object.mode_set(mode='EDIT')
children=[b for b in rig.data.edit_bones if not b.parent]
root=rig.data.edit_bones.new('CourseOrigin');root.head=(0,0,0);root.tail=(.13,0,0);root.use_deform=False
for b in children:b.parent=root
bpy.ops.object.mode_set(mode='OBJECT')
group=lambda o,n:o.vertex_groups.get(n) or o.vertex_groups.new(name=n)
def clamp(x):return min(1,max(0,x))
for o in meshes:
 o.parent=rig;o.matrix_parent_inverse=Matrix.Identity(4)
 if not any(m.type=="ARMATURE" for m in o.modifiers):o.modifiers.new("Horse skin","ARMATURE").object=rig
 for v in o.data.vertices:
  x,y,z=v.co
  if o.name.startswith("Sphere"):
   # The original corneas sat ~2.6 mm behind the eyelid surface at centre.
   v.co.y+=.007*(1 if y>0 else -1)
   group(o,"Bone.002").add([v.index],1,'REPLACE')
  elif o.name=="BezierCurve":
   chest=clamp((.78-x)/.25);head=clamp((x-1.49)/.24)
   for n,w in (("Bone",chest),("Bone.001",1-head-chest),("Bone.002",head)):
    if w>.00001:group(o,n).add([v.index],w,'REPLACE')
  elif o.name=="BezierCurve.005":
   down=clamp((1.51-z)/.35)
   for n,w in (("Bone.003",1-down),("Bone.004",down)):
    if w>.00001:group(o,n).add([v.index],w,'REPLACE')
 if o.name.startswith("Sphere"):
  # Legacy Blender Internal mapped the eye image without a stored UV set.
  # Project the iris onto the two lateral corneas and preserve the visible pupil.
  eye_uv=o.data.uv_layers.new(name='Cornea')
  center=sum((v.co for v in o.data.vertices),Vector())/len(o.data.vertices)
  for loop in o.data.loops:
   d=o.data.vertices[loop.vertex_index].co-center
   eye_uv.data[loop.index].uv=(.5+d.x*7.4,.5+d.z*10.5)
 for m in o.modifiers:
  if m.type=='ARMATURE':m.use_deform_preserve_volume=False
 for f in o.data.polygons:f.use_smooth=True
# At the groin the old auto-weights attached one small surface patch almost
# entirely to opposite hocks. Gradually restore the midline to the pelvic trunk.
def smooth(a,b,x):
 t=clamp((x-a)/(b-a));return t*t*(3-2*t)
trunk=body.vertex_groups['Bone'].index
weights=[]
for v in body.data.vertices:
 x,y,z=v.co; anchor=(1-smooth(.01,.28,abs(y)))*smooth(.66,.93,z)*smooth(-.91,-.63,x)*(1-smooth(-.18,.06,x))
 w={g.group:g.weight for g in v.groups}
 if anchor>0:
  for k in w:w[k]*=(1-.58*anchor)
  w[trunk]=w.get(trunk,0)+.58*anchor
 weights.append(w)
neighbors=[set() for _ in weights]
for e in body.data.edges:
 a,b=e.vertices;neighbors[a].add(b);neighbors[b].add(a)
for _ in range(3):
 updated=[]
 for i,w in enumerate(weights):
  x,y,z=body.data.vertices[i].co
  blend=.42*smooth(.22,.43,z)*(1-smooth(.78,.91,z))
  if not blend:updated.append(w);continue
  new={k:(1-blend)*v for k,v in w.items()}
  for j in neighbors[i]:
   for k,v in weights[j].items():new[k]=new.get(k,0)+v*blend/len(neighbors[i])
  updated.append(new)
 weights=updated
for i,w in enumerate(weights):
 total=sum(w.values())
 if total:
  for k,value in w.items():body.vertex_groups[k].add([i],value/total,'REPLACE')
for obj in list(sc.objects):
 if obj not in meshes and obj!=rig:bpy.data.objects.remove(obj,do_unlink=True)
def material(name,color_img,normal_img,rough):
 m=bpy.data.materials[name];m.use_nodes=True
 n=m.node_tree.nodes;n.clear();out=n.new('ShaderNodeOutputMaterial');shader=n.new('ShaderNodeBsdfPrincipled');links=m.node_tree.links
 shader.inputs['Roughness'].default_value=rough;shader.inputs['Specular'].default_value=.21 if rough>.45 else .46
 links.new(shader.outputs['BSDF'],out.inputs['Surface'])
 tex=n.new('ShaderNodeTexImage');tex.image=bpy.data.images[color_img]
 links.new(tex.outputs['Color'],shader.inputs['Base Color'])
 if normal_img:
  normal=n.new('ShaderNodeTexImage');normal.image=bpy.data.images[normal_img];normal.image.colorspace_settings.name='Non-Color'
  bump=n.new('ShaderNodeNormalMap');bump.inputs['Strength'].default_value=.40;links.new(normal.outputs['Color'],bump.inputs['Color']);links.new(bump.outputs['Normal'],shader.inputs['Normal'])
 return m
material("Material","HorseMain4k00.png","HorseMain4k00Norm00.p",.72)
material("Eye_brown","eye_texture.bmp.001",None,.19)
material("Material.003","Hair12Main2k.png","Hair12Main2kNorm.png",.65)
with bpy.data.libraries.load(str(donor),link=False) as (src,dst):
 dst.objects=["HorseRig","Tessalian_horse"]
source=dst.objects[0];sc.collection.objects.link(source)
donor_body=dst.objects[1];sc.collection.objects.link(donor_body)
source.animation_data_create();source.animation_data.action=bpy.data.actions["HorseGallop"]
B=source.data.bones;P=source.pose.bones
# Angles projected in the anatomical sagittal plane. Use real intermediate
# elbow and hock joint positions instead of the donor FBX bone-tail stubs.
mapping={
 'Bone':('Horse_Spine','Horse_Neck'),
 'Bone.001':('Horse_Neck','Horse_Head'),
 'Bone.002':('Horse_Head','PhotoNose'),
 'Bone.001_L':('Horse_ear_R','Horse_ear_2_R'),
 'Bone.001_R':('Horse_ear_L','Horse_ear_2_L'),
 'Bone.003':('Horse_Tail','Horse_Tail_3'),'Bone.004':('Horse_Tail_3','Horse_Tail_8')}
for target_side, donor_side in [('L','R'),('R','L')]:
 front=['Horse_shoulder','Horse_Arm','Horse_Forearm','Horse_Hoof'];back=['Horse_Femur','Horse_Leg','Horse_Shin','Horse_Hoof_back']
 for j,name in enumerate(front[:-1]):mapping['Bone_'+target_side+('' if j==0 else '.%03d'%j)]=(name+'_'+donor_side,front[j+1]+'_'+donor_side)
 for j,name in enumerate(back[:-1]):mapping['Bone_'+target_side+'.%03d'%(j+3)]=(name+'_'+target_side,back[j+1]+'_'+target_side)
def angle(d):return atan2(d.z,d.x)
def change(pair):
 a,b=pair;d0=B[b].head_local-B[a].head_local;d1=P[b].head-P[a].head
 return (angle(d1)-angle(d0)+pi)%(2*pi)-pi
action=bpy.data.actions.new("Candidate_GallopStudy");rig.animation_data_create();rig.animation_data.action=action
for f in range(15):
 sc.frame_set(f);deltas={n:change(pair) for n,pair in mapping.items()}
 for tail,amount in (('Bone.003',.38),('Bone.004',.58)):
  deltas[tail]=deltas['Bone']+(deltas[tail]-deltas['Bone'])*amount
 # Donor body lift/horizontal oscillation at the hip, in metres.
 displacement=P['Horse_Spine'].head-B['Horse_Spine'].head_local
 for name in mapping:
  b=rig.data.bones[name];p=rig.pose.bones[name];q=b.matrix_local.to_quaternion()
  own=deltas[name]; par=deltas.get(b.parent.name,0) if b.parent else 0
  p.rotation_mode='QUATERNION';p.rotation_quaternion=q.inverted()@Quaternion((0,1,0),-(own-par))@q
  p.keyframe_insert(data_path='rotation_quaternion',frame=f,group=name)
  if b.parent.name=='CourseOrigin':
   p.location=q.inverted()@displacement;p.keyframe_insert(data_path='location',frame=f,group=name)
for fc in action.fcurves:
 for k in fc.keyframe_points:k.interpolation='LINEAR'
# Donor body still supplies measured contact heights below.
sc.frame_start=0;sc.frame_end=14;sc.render.fps=24
sc.frame_set(0);bpy.context.view_layer.update()
# Extract each leg's lowest skin vertices by dominant distal bone. Compare phase
# separation, ground penetration and stretch between adjacent skinned vertices.
lowest={};stats=[]
edges=[(e.vertices[0],e.vertices[1],(body.data.vertices[e.vertices[0]].co-body.data.vertices[e.vertices[1]].co).length) for e in body.data.edges]
for n in ['Bone_L.002','Bone_R.002','Bone_L.005','Bone_R.005']:
 idx=body.vertex_groups[n].index;ids=[v.index for v in body.data.vertices if any(g.group==idx and g.weight>.55 for g in v.groups)]
 threshold=min(body.data.vertices[i].co.z for i in ids)+.065;lowest[n]=[i for i in ids if body.data.vertices[i].co.z<threshold]
source_hooves={"Bone_L.002":"Horse_Hoof_R","Bone_R.002":"Horse_Hoof_L","Bone_L.005":"Horse_Hoof_back_L","Bone_R.005":"Horse_Hoof_back_R"}
srcsets={n:[v.index for v in donor_body.data.vertices if any(g.group==donor_body.vertex_groups[k].index and g.weight>=.5 for g in v.groups)] for n,k in source_hooves.items()}
def heights(obj,groups):
 vs=obj.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices
 return {n:min(vs[i].co.z for i in ids) for n,ids in groups.items()}
samples=[];corrections=[]
for f in range(15):
 sc.frame_set(f);samples.append(heights(donor_body,srcsets));corrections.append(heights(body,lowest))
baseline=min(min(row.values()) for row in samples)
roots=[p for p in rig.pose.bones if p.parent and p.parent.name=='CourseOrigin']
for f in range(15):
 sc.frame_set(f)
 lift=min(samples[f].values())-baseline - min(corrections[f].values())
 for p in roots:
  p.location+=p.bone.matrix_local.to_quaternion().inverted()@Vector((0,0,lift))
  p.keyframe_insert(data_path='location',frame=f,group=p.name)
for fc in action.fcurves:
 for k in fc.keyframe_points:k.interpolation='LINEAR'
bpy.data.objects.remove(donor_body,do_unlink=True);bpy.data.objects.remove(source,do_unlink=True)
for step in range(57):
 f=step/4
 sc.frame_set(int(f),subframe=f-int(f));dg=bpy.context.evaluated_depsgraph_get();obj=body.evaluated_get(dg);vs=obj.data.vertices
 floor={n:round(min(vs[i].co.z for i in ids),5) for n,ids in lowest.items()}
 ratios=sorted((vs[a].co-vs[b].co).length/d for a,b,d in edges if d>.006)
 stats.append(dict(frame=f,floor=floor,p99=ratios[round(len(ratios)*.99)],maxStretch=max(ratios)))
(work/'motion.json').write_text(json.dumps(stats,indent=2))
sc.frame_set(0)
rig.name='StudyHorse';body.name='CandidateBody'
for o in meshes:
 if o.name=='BezierCurve':o.name='CandidateMane'
 elif o.name=='BezierCurve.005':o.name='CandidateTail'
for o in sc.objects:o.select_set(False)
rig.select_set(True);bpy.context.view_layer.objects.active=rig
for o in meshes:o.select_set(True)
bpy.ops.export_scene.fbx(filepath=str(work/'CoatStudyGallop.fbx'),use_selection=True,object_types={'ARMATURE','MESH'},
    axis_forward='-Y',axis_up='Z',add_leaf_bones=False,use_armature_deform_only=False,
    bake_anim=True,bake_anim_use_all_actions=False,bake_anim_use_nla_strips=False,
    bake_anim_simplify_factor=0,path_mode='COPY',embed_textures=True)
# Cycle floor is a measured contact reference in the review scene.
ground=min(min(i['floor'].values()) for i in stats)
def light(name,pos,power,size,color):
 bpy.ops.object.light_add(type='AREA',location=pos);o=bpy.context.object;o.name=name;o.data.energy=power;o.data.shape='DISK';o.data.size=size;o.data.color=color;o.rotation_euler=(Vector((0,0,.85))-o.location).to_track_quat('-Z','Y').to_euler()
light('Soft daylight',(1.8,-3.4,5.2),400,4.0,(1,.92,.81))
light('Cool sky',(-2.2,3.2,3.9),320,3.8,(.78,.88,1))
light('Face lift',(2.9,1.4,2.7),120,2.5,(1,.91,.82))
bpy.ops.mesh.primitive_plane_add(size=200,location=(0,0,ground-.002));floor=bpy.context.object;floor.name='ReviewFloor'
m=bpy.data.materials.new("ReviewFloor");m.diffuse_color=(.13,.15,.12,1);floor.data.materials.append(m)
sc.world=bpy.data.worlds.new('StudioSky');sc.world.use_nodes=True;sc.world.node_tree.nodes['Background'].inputs[0].default_value=(.39,.46,.54,1);sc.world.node_tree.nodes['Background'].inputs[1].default_value=.42
bpy.ops.object.camera_add(location=(2.6,-6.2,2.20));cam=bpy.context.object;look=Vector((.06,0,1.05));cam.rotation_euler=(look-cam.location).to_track_quat('-Z','Y').to_euler();cam.data.type='ORTHO';cam.data.ortho_scale=4.68;sc.camera=cam
sc.render.engine='CYCLES';sc.cycles.samples=12;sc.cycles.use_denoising=True;sc.render.resolution_x=880;sc.render.resolution_y=570;sc.render.resolution_percentage=100;sc.render.film_transparent=False
sc.view_settings.view_transform='Standard'
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(work/'CoatStudy.blend'))
for frame in (1,8):
 sc.frame_set(frame);sc.render.filepath=str(work/('phase-%02d.png'%frame));bpy.ops.render.render(write_still=True)
print("COMPLETE",ground, max(i['maxStretch'] for i in stats))


