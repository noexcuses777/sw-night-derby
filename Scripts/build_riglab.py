"""Blender 3.3 LTS background script. Arguments after -- are the source GLB and output directory."""
import json
import math
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, str(Path(__file__).resolve().parent))
from riglab_gltf import NativeRun, Scene

source, destination = sys.argv[sys.argv.index('--')+1:]
out = Path(destination).resolve()
(out/'Textures').mkdir(parents=True, exist_ok=True)
src = Scene(source)
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.render.fps = 24
sc.unit_settings.system = 'METRIC'
bpy.context.preferences.filepaths.save_version=0
swap = np.eye(4)[[2,0,1,3]]
bind = src.world(None, 0)
first = src.world('run', 0)
native=NativeRun(src, out/'Source'/'horse_gallop.dae')
names = [n['name'] for n in src.nodes]
idx = {n:i for i,n in enumerate(names)}
specs = {}
material_cache={}
material_specs={}


def image_of(index):
    d=src.doc['images'][src.doc['textures'][index]['source']]
    b=src.doc['bufferViews'][d['bufferView']]
    target=out/'Textures'/(d['name']+'.png')
    if not target.exists():
        off=b.get('byteOffset',0)
        target.write_bytes(src.bin[off:off+b['byteLength']])
    return bpy.data.images.load(str(target),check_existing=True)


def material(index):
    if index in material_cache:
        return material_cache[index]
    d=src.doc['materials'][index]
    mat=bpy.data.materials.new(d['name'])
    mat.use_nodes=True
    nodes=mat.node_tree.nodes
    link=mat.node_tree.links.new
    surface=nodes.get('Principled BSDF')
    surface.inputs['Roughness'].default_value=.82
    def channel(key):
        n=nodes.new('ShaderNodeTexImage')
        n.image=image_of(key)
        return n
    tex=channel(d['pbrMetallicRoughness']['baseColorTexture']['index'])
    link(tex.outputs['Color'],surface.inputs['Base Color'])
    if d.get('alphaMode')=='MASK':
        mat.blend_method='CLIP'
        link(tex.outputs['Alpha'],surface.inputs['Alpha'])
    if 'normalTexture' in d:
        normal=channel(d['normalTexture']['index'])
        normal.image.colorspace_settings.name='Non-Color'
        convert=nodes.new('ShaderNodeNormalMap')
        link(normal.outputs['Color'],convert.inputs['Color'])
        link(convert.outputs[0],surface.inputs['Normal'])
    role='coat' if d['name']=='horse_brown' else None
    material_specs[mat.name]={'base':Path(tex.image.filepath).name,'rgb':[1,1,1],
            'roughness':.82,'metallic':0,'mask':d.get('alphaMode')=='MASK'}
    if 'normalTexture' in d:material_specs[mat.name]['normal']=Path(normal.image.filepath).name
    if role:material_specs[mat.name]['role']=role
    material_cache[index]=mat
    return mat


def ortho(m):
    loc,rot,_=Matrix(m.tolist()).decompose()
    return Matrix.Translation(loc) @ rot.to_matrix().to_4x4()


def clean(i):
    return names[i].split('.')[0].replace('-','_')


def move(m,v):
    return (m[:3,:3]@v.T).T+m[:3,3]


def bind_object(mesh,name,verts,faces,uv,groups,mats):
    data=bpy.data.meshes.new(name)
    data.from_pydata(verts.tolist(),[],faces.tolist())
    data.update()
    obj=bpy.data.objects.new(name,data)
    sc.collection.objects.link(obj)
    for mat in mats:
        data.materials.append(mat)
    if uv is not None:
        layer=data.uv_layers.new(name='UVMap')
        for loop in data.loops:
            u,v=uv[loop.vertex_index]
            layer.data[loop.index].uv=(float(u),float(1-v))
    for poly in data.polygons:
        poly.use_smooth=True
    for bone, items in groups.items():
        vg=obj.vertex_groups.new(name=bone)
        for i,w in items:
            vg.add([int(i)],float(w),'REPLACE')
    mesh.append(obj)
    return obj


def part(spec, node, prefix):
    ob=src.nodes[node]
    prim=src.doc['meshes'][ob['mesh']]['primitives'][0]
    a=prim['attributes']
    pos=src.access(a['POSITION'])
    groups={}
    if 'skin' in ob:
        skin=src.doc['skins'][ob['skin']]
        ids=skin['joints']
        ibms=src.access(skin['inverseBindMatrices']).reshape((-1,4,4)).transpose(0,2,1)
        joint=src.access(a['JOINTS_0'])
        weights=src.access(a['WEIGHTS_0'])
        picks=set(int(i) for i in joint[weights>0])
        extra=({'prop_saddle','Horse_Head','Horse_Hoof_R','Horse_Hoof_L','Horse_Hoof_back_L','Horse_Hoof_back_R'} if node==442
               else {'head','hand_L','hand_R','arm_L','arm_R','forearm_L','forearm_R','hip','neck','chest','leg_L','leg_R','foot_L','foot_R'} if node==219 else set())
        picks.update(i for i,n in enumerate(ids) if clean(n) in extra)
        base=bind[ids[0]]@ibms[0]
        coord=swap@base
        chosen={ids[i]:prefix+clean(ids[i]) for i in picks}
        for i in sorted(picks):
            n=ids[i]
            parent=src.parents.get(n)
            while parent is not None and parent not in chosen:
                parent=src.parents.get(parent)
            bone=chosen[n]
            rest=ortho(coord@np.linalg.inv(ibms[i]))
            correction=ibms[i]@np.linalg.inv(coord)@np.asarray(rest)
            spec['bones'][bone]=(n,chosen.get(parent,'Root'),rest,correction)
            verts,slots=np.where((joint==i)&(weights>0))
            groups[bone]=list(zip(verts,weights[verts,slots]))
    else:
        coord=swap@bind[node]
        name='Face'
        rest=ortho(coord)
        spec['bones'][name]=(node,'head',rest,np.linalg.inv(coord)@np.asarray(rest))
        groups[name]=[(i,1) for i in range(len(pos))]
    presets=[] if node==219 else [material(prim['material'])]
    return bind_object(spec['mesh'],clean(node),move(coord,pos),src.access(prim['indices']).reshape(-1,3),
                       src.access(a['TEXCOORD_0']),groups,presets)


def solid(name,color,rough=.55,metal=0):
    m=bpy.data.materials.new(name)
    m.diffuse_color=(*color,1)
    m.use_nodes=True
    bs=m.node_tree.nodes.get('Principled BSDF')
    bs.inputs['Base Color'].default_value=m.diffuse_color
    bs.inputs['Roughness'].default_value=rough
    bs.inputs['Metallic'].default_value=metal
    material_specs[name]={'rgb':list(color),'roughness':rough,'metallic':metal,'mask':False}
    return m


def fabric(name,color):
    mat=solid(name,color,.82)
    size=256
    yy,xx=np.mgrid[:size,:size]
    weave=.91+.045*np.cos(xx*np.pi/2)+.028*np.sin(yy*np.pi/3)*np.cos(xx*np.pi/8)
    lum=1.055*np.power(np.array(color),1/2.4)-.055
    rgb=np.clip(weave[:,:,None]*lum[None,None,:],0,1)
    image=bpy.data.images.new(name+'_BaseColor',width=size,height=size,alpha=False)
    image.pixels.foreach_set(np.dstack([rgb,np.ones((size,size))]).astype('f4').ravel())
    image.filepath_raw=str(out/'Textures'/(name+'_BaseColor.png'));image.file_format='PNG';image.save()
    sample=mat.node_tree.nodes.new('ShaderNodeTexImage');sample.image=image
    mat.node_tree.links.new(sample.outputs['Color'],mat.node_tree.nodes['Principled BSDF'].inputs['Base Color'])
    material_specs[name]['base']=Path(image.filepath_raw).name
    material_specs[name]['rgb']=[1,1,1]
    if name in ('Silks','SaddleCloth'):
        material_specs[name]['role']={'Silks':'silk','SaddleCloth':'cloth'}[name]
    return mat


def point_rotation(axis,rad,point):
    return Matrix.Translation(point) @ Matrix.Rotation(rad,4,axis) @ Matrix.Translation(-point)


def pose_for(spec,w):
    return {name:Matrix((swap@w[node]@correction).tolist()) for name,(node,parent,rest,correction) in spec['bones'].items()}


def family(s,name):
    group={name}
    for _ in s['bones']:
        updated=group|{b for b,(_,p,_,_) in s['bones'].items() if p in group}
        if updated==group:break
        group=updated
    return group


def forward_posture(s,m):
    def adjust(b,r):
        for c in family(s,b):m[c]=r@m[c]
    def align(b,c,d):
        start=m[b].translation
        q=(m[c].translation-start).rotation_difference(d)
        adjust(b,Matrix.Translation(start)@q.to_matrix().to_4x4()@Matrix.Translation(-start))
    left=m['arm_L'].translation;right=m['arm_R'].translation
    delta=left-right
    straighten=delta.rotation_difference(Vector((0,1,0)))
    p=m['chest'].translation
    turn=Quaternion().slerp(straighten,.76).to_matrix().to_4x4()
    adjust('chest',Matrix.Translation(p)@turn@Matrix.Translation(-p))
    adjust('chest',point_rotation('Y',.24,m['chest'].translation))
    p=(m['arm_L'].translation+m['arm_R'].translation)*.5
    for side,sign in [('L',1),('R',-1)]:
        upper,lower,hand=('arm_'+side,'forearm_'+side,'hand_'+side)
        root=m[upper].translation
        l1=(m[lower].translation-root).length;l2=(m[hand].translation-m[lower].translation).length
        target=p+Vector((.405,sign*.118,-.115))
        direct=(target-root).normalized()
        distance=max(abs(l1-l2)+.003,min(l1+l2-.005,(target-root).length))
        along=(l1*l1-l2*l2+distance*distance)/(2*distance)
        pole=Vector((-.6,sign*.8,-.2))
        ort=(pole-direct*direct.dot(pole)).normalized()
        elbow=root+direct*along+ort*math.sqrt(max(0,l1*l1-along*along))
        align(upper,lower,elbow-root)
        align(lower,hand,root+distance*direct-elbow)
        m['ReinGrip_'+side]=m[hand].copy()


def prop(spec,bone,name,verts,faces,mat):
    # Input is authored on the moving animal at run frame zero. Move it into bind space.
    animated=pose_for(spec,first)[bone]
    inverse=spec['bones'][bone][2] @ animated.inverted_safe()
    arr=np.array([list(inverse@Vector(v)) for v in verts])
    return bind_object(spec['mesh'],name,arr,np.asarray(faces),None,
                       {bone:[(i,1.) for i in range(len(verts))]},[mat])


def accessories():
    rider=specs['Rider']
    horse=specs['Horse']
    # Move the reference portrait along with the newly balanced sport posture.
    raw_pose=pose_for(rider,first)
    def add_anchor(name,driver,parent='Root'):
        rest=ortho(swap@bind[driver])
        rider['bones'][name]=(driver,parent,rest,np.linalg.inv(swap@bind[driver])@np.asarray(rest))
    for side in ('L','R'):
        rider['bones']['ReinGrip_'+side]=(rider['bones']['hand_'+side][0],'Root',*rider['bones']['hand_'+side][2:])
    add_anchor('BitAnchor',18)
    def marker(spec,name,driver,parent,p):
        m=Matrix.Translation(Vector(p))
        correction=np.linalg.inv(swap@first[driver])@np.asarray(m)
        rest=ortho(swap@bind[driver]@correction)
        spec['bones'][name]=(driver,parent,rest,correction)
    body=src.posed(442,first)[:,[2,0,1]]
    nose=body[(body[:,0]>body[body[:,2]>1.2,0].max()-.015)&(body[:,2]>1.2)].mean(0)
    marker(horse,'PhotoNose',18,'Horse_Head',nose)
    face=src.posed(142,first)[:,[2,0,1]]
    center=(face.min(0)+face.max(0))*.5
    marker(rider,'CameraEye',142,'neck',(face.max(0)[0]-.016,center[1],face.max(0)[2]-.082))
    gear_pose=pose_for(rider,first)
    forward_posture(rider,gear_pose)
    face=src.posed(142,first)[:,[2,0,1]]
    cx,cy,cz=(face.min(0)+face.max(0))/2
    top=face.max(0)[2]
    # Helmet with a rolled rear rim and a projecting flexible peak.
    vv=[]; ff=[]
    for j in range(9):
        t=(j/8)*math.pi*.5
        for i in range(40):
            a=i/40*2*math.pi
            vv.append((cx+.127*math.cos(t)*math.cos(a),cy+.097*math.cos(t)*math.sin(a),
                       top-.057+.093*math.sin(t)+.018*math.cos(t)*math.cos(a)))
        if j:
            for i in range(40):
                a=(j-1)*40+i;b=(j-1)*40+(i+1)%40
                ff.extend([(a,b,b+40),(a,b+40,a+40)])
    silk=fabric('Silks',(.023,.098,.21))
    prop(rider,'Face','HelmetSilk',vv,ff,silk)
    brim=[(cx+.088,cy-.085,top-.048),(cx+.15,cy-.073,top-.047),(cx+.184,cy-.03,top-.052),
          (cx+.185,cy+.03,top-.052),(cx+.15,cy+.073,top-.047),(cx+.088,cy+.085,top-.048)]
    prop(rider,'Face','HelmetPeak',brim,[(0,i,i+1) for i in range(1,5)],solid('Peak',(.038,.027,.021)))
    tunic=next(o for o in rider['mesh'] if o.name=='m_tunic_short')
    trim=fabric('SilkGold',(.75,.39,.072))
    pants=fabric('Breeches',(.76,.73,.61))
    boot=solid('BootLeather',(.035,.023,.018),.39)
    gloves=solid('Glove',(.09,.058,.038),.68)
    tunic.data.materials.clear()
    for mat in (silk,trim,pants,boot,gloves):tunic.data.materials.append(mat)
    for poly in tunic.data.polygons:
        z=poly.center.z
        groups={}
        for v in poly.vertices:
            for g in tunic.data.vertices[v].groups:
                n=tunic.vertex_groups[g.group].name
                groups[n]=groups.get(n,0)+g.weight
        name=max(groups,key=groups.get).lower()
        if any(part in name for part in ('hand','finger')):slot=4
        elif any(part in name for part in ('thigh','leg','foot','hip')) and z<2.48:slot=3 if z<2.03 else 2
        elif (abs(poly.center.y)>.19 and z>2.75) or (2.60<z<2.67):slot=1
        else:slot=0
        poly.material_index=slot
    # Contoured saddle skirt, quilted cloth and leather seat over the spine.
    leather=solid('SaddleLeather',(.10,.043,.023),.59)
    pad=fabric('SaddleCloth',(.026,.104,.096))
    hverts=src.posed(442,first)[:,[2,0,1]]
    hfaces=src.access(src.doc['meshes'][0]['primitives'][0]['indices']).reshape(-1,3)
    skin=BVHTree.FromPolygons(hverts.tolist(),hfaces.tolist(),all_triangles=True)
    def skin_point(center,direction,offset):
        dr=Vector(direction).normalized()
        loc,n,face,dist=skin.ray_cast(Vector(center)+dr*1.2,-dr,1.15)
        return Vector(center)+dr*.32 if loc is None else loc+n*offset
    for is_seat,mat in ((False,pad),(True,leather)):
        rows,cols=13,15
        vv=[];ff=[]
        for j in range(rows):
            u=j/(rows-1)
            for i in range(cols):
                v=2*i/(cols-1)-1
                angle=v*(.82 if is_seat else 1.24)*(.78+.22*math.sin(math.pi*u)**.40)
                x=(-.44 if is_seat else -.52)+(.66 if is_seat else .80)*u+.022*v*v
                offset=.014 if not is_seat else .032+.033*(abs(u-.5)*2)**2
                vv.append(skin_point((x,0,1.02),(0,math.sin(angle),math.cos(angle)),offset))
                if i and j:
                    k=j*cols+i
                    ff.extend([(k-cols-1,k,k-1),(k-cols-1,k-cols,k)])
        prop(horse,'prop_saddle','SaddleSeat' if is_seat else 'QuiltedPad',vv,ff,mat)
    def tube(points,radius):
        vv=[];ff=[]
        for i,pt in enumerate(points):
            tangent=(points[min(len(points)-1,i+1)]-points[max(0,i-1)]).normalized()
            normal=tangent.cross(Vector((0,0,1)))
            if normal.length<.02:normal=tangent.cross(Vector((0,1,0)))
            normal.normalize();other=tangent.cross(normal).normalized()
            for k in range(8):
                a=math.tau*k/8
                vv.append(pt+radius*(math.cos(a)*normal+math.sin(a)*other))
                if i:
                    j=i*8+k;l=i*8+(k+1)%8
                    ff.extend([(j-8,l-8,l),(j-8,l,j)])
        return vv,ff
    metal=solid('BitMetal',(.47,.43,.32),.32,.78)
    for side,sign in [('L',1),('R',-1)]:
        bit=Vector((1.54,sign*.105,1.59))
        cheek=[bit, Vector((1.435,sign*.123,1.72)),Vector((1.32,sign*.095,1.86)),Vector((1.27,sign*.07,1.902))]
        prop(horse,'Horse_Head','Cheekpiece_'+side,*tube(cheek,.010),leather)
        ring=[bit+Vector((.022*math.cos(k*math.tau/16),0,.022*math.sin(k*math.tau/16))) for k in range(17)]
        prop(horse,'Horse_Head','BitRing_'+side,*tube(ring,.004),metal)
        hand='ReinGrip_'+side
        grip=gear_pose[hand].translation
        curve=[]
        for k in range(15):
            u=k/14
            p=bit.lerp(grip,u)
            p.z-=.12*math.sin(math.pi*u)
            p.y+=sign*.165*math.sin(math.pi*u)
            curve.append(p)
        vv,ff=tube(curve,.007)
        rest=[];weights={'BitAnchor':[],hand:[]}
        da=gear_pose['BitAnchor']@rider['bones']['BitAnchor'][2].inverted_safe()
        db=gear_pose[hand]@rider['bones'][hand][2].inverted_safe()
        for k,v in enumerate(vv):
            u=(k//8)/14
            mixed=Matrix((np.asarray(da)*(1-u)+np.asarray(db)*u).tolist())
            rest.append(list(mixed.inverted_safe()@v))
            if u<1:weights['BitAnchor'].append((k,1-u))
            if u>0:weights[hand].append((k,u))
        bind_object(rider['mesh'],'Rein_'+side,np.array(rest),np.array(ff),None,weights,[leather])
        foot='foot_'+side
        anchor=raw_pose[foot].translation+Vector((.10,0,-.045))
        stirrup=[anchor+Vector((0,sign*y,z)) for y,z in [(-.070,0),(.070,0),(.055,.065),(.012,.135),(-.012,.135),(-.055,.065),(-.070,0)]]
        prop(rider,foot,'Stirrup_'+side,*tube(stirrup,.008),metal)
    nose=Vector((1.50,0,1.65));ring=[]
    for k in range(33):
        a=math.tau*k/32
        ray=Vector((.62*math.sin(a),math.cos(a),.79*math.sin(a))).normalized()
        # Only intersect the muzzle cross-section. A longer ray can also hit the chest.
        point,normal,_,_=skin.ray_cast(nose+ray*.19,-ray,.18)
        ring.append(point+normal*.009 if point is not None else nose+ray*.103)
    prop(horse,'Horse_Head','Noseband',*tube(ring,.009),leather)


def make_rig(label,nodes):
    spec={'bones':{},'mesh':[]}
    specs[label]=spec
    for node,prefix in nodes:
        part(spec,node,prefix)
    return spec


def finalize(label,s):
    data=bpy.data.armatures.new(label+'Skeleton')
    rig=bpy.data.objects.new(label+'Rig',data)
    sc.collection.objects.link(rig)
    bpy.context.view_layer.objects.active=rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    root=data.edit_bones.new('Root')
    root.head=(0,0,0);root.tail=(0,.15,0)
    for name,(_,_,rest,_) in s['bones'].items():
        b=data.edit_bones.new(name);b.head=(0,0,0);b.tail=(0,.13,0)
        b.matrix=rest;b.length=.13
    for name,(_,parent,_,_) in s['bones'].items():
        data.edit_bones[name].parent=data.edit_bones[parent]
    bpy.ops.object.mode_set(mode='OBJECT')
    for o in s['mesh']:
        o.parent=rig
        mod=o.modifiers.new('Skin','ARMATURE');mod.object=rig
    rig.animation_data_create()
    s['rig']=rig
    s['rests']={b.name:b.matrix_local.copy() for b in data.bones}
    bpy.ops.object.select_all(action='DESELECT')


def gesture(m,s,t):
    def envelope(a,b):
        f=max(0.,min(1.,(t-a)/(b-a)));return f*f*(3.-2.*f)
    lift=envelope(.23,.96)*(1-envelope(2.45,3.22))
    glance=envelope(1.5,2.05)*(1-envelope(2.72,3.45))
    if not lift and not glance: return
    def descendants(b):
        return [b.name]+[child.name for child in b.children_recursive]
    rig=s['rig']
    def apply_chain(name,rotation):
        for child in descendants(rig.pose.bones[name]):
            if child in m: m[child]=rotation@m[child]
    apply_chain('chest',point_rotation('Y',-.15*lift,m['chest'].translation))
    apply_chain('neck',point_rotation('Z',-.85*glance,m['neck'].translation))
    # Open the right elbow above the shoulder. Its parent pivot stays attached.
    def aim(parent,child,direction):
        v=m[child].translation-m[parent].translation
        q=v.normalized().rotation_difference(Vector(direction).normalized())
        p=m[parent].translation
        rot=Quaternion().slerp(q,lift).to_matrix().to_4x4()
        apply_chain(parent,Matrix.Translation(p)@rot@Matrix.Translation(-p))
    aim('arm_R','forearm_R',(-.10,-.65,.76))
    aim('forearm_R','hand_R',(.18,.10,.97))


def key_motion(label,s,name,clip,frames):
    rig=s['rig']; rests=s['rests']
    action=bpy.data.actions.new(label+name)
    action.use_fake_user=True
    rig.animation_data.action=action
    seconds=src.duration(clip)
    previous={}
    for half_frame in range(2*frames+1):
        frame=half_frame*.5
        t=frame/24
        clock=t%seconds if name=='Celebrate' else min(seconds,t)
        m=pose_for(s,native.sample(clock/seconds) if clip=='run' else src.world(clip,clock))
        if label=='Rider':forward_posture(s,m)
        if name=='Celebrate': gesture(m,s,t)
        m['Root']=Matrix.Identity(4)
        for bone,(_,parent,_,_) in s['bones'].items():
            pb=rig.pose.bones[bone]
            loc,rot,scale=(rests[bone].inverted_safe()@rests[parent]@m[parent].inverted_safe()@m[bone]).decompose()
            if bone in previous:rot.make_compatible(previous[bone])
            previous[bone]=rot.copy()
            pb.location=loc;pb.rotation_quaternion=rot;pb.scale=scale
            for propname in ('location','rotation_quaternion','scale'):
                pb.keyframe_insert(propname,frame=frame,group=bone)
    for curve in action.fcurves:
        for point in curve.keyframe_points: point.interpolation='LINEAR'
    return action


def export(s,base,action=None):
    bpy.ops.object.select_all(action='DESELECT')
    rig=s['rig']
    bpy.context.view_layer.objects.active=rig
    rig.select_set(True)
    rig.animation_data.action=action
    for bone in rig.pose.bones: bone.matrix_basis=Matrix.Identity(4)
    # FBX bind-pose records are written with the skinned mesh. UE imports the motion with
    # mesh import disabled and a selected existing skeleton, preserving this same bind pose.
    for obj in s['mesh']: obj.select_set(True)
    sc.frame_start=0;sc.frame_end=round(action.frame_range[1]) if action else 1
    sc.frame_set(0)
    bpy.ops.export_scene.fbx(filepath=str(out/(base+'.fbx')),use_selection=True,
            axis_forward='-Y',axis_up='Z',apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',
            add_leaf_bones=False,bake_anim=action is not None,bake_anim_use_all_actions=False,
            bake_anim_use_nla_strips=False,bake_anim_step=.5,bake_anim_simplify_factor=0,path_mode='RELATIVE')


make_rig('Horse',[(442,''),(350,'Mane_'),(437,'Tail_')])
make_rig('Rider',[(219,''),(142,'')])
accessories()
(out/'materials.json').write_text(json.dumps(material_specs,indent=2),encoding='utf8')
for label,s in specs.items():
    finalize(label,s)
    export(s,label)
    for name,clip,frames in [('Gallop','run',14),('Idle','idle',48)]+([('Celebrate','run',98)] if label=='Rider' else []):
        action=key_motion(label,s,name,clip,frames)
        export(s,label+name,action)
    s['rig'].animation_data.action=bpy.data.actions[label+'Gallop']
sc.frame_start=0;sc.frame_end=14;sc.frame_set(0)
for image in bpy.data.images:
    if image.filepath:
        image.filepath='//Textures/'+Path(bpy.path.abspath(image.filepath)).name
bpy.ops.wm.save_as_mainfile(filepath=str(out/'RigLab.blend'))
print('DERBY_RIGLAB_EXPORTED',flush=True)
