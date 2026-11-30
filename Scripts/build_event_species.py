"""Blender 3.3+ offline build of the field's independent skeletal meshes and gaits."""
import json
import math
from pathlib import Path
import sys

import bpy
import numpy as np
from mathutils import Matrix

sys.path.insert(0,str(Path(__file__).resolve().parent))
from riglab_gltf import Scene

out=Path(__file__).resolve().parents[1]/"ArtSource"/"EventField"
textures=out/"Textures"
textures.mkdir(exist_ok=True)
# Source metres → ring presentation metres, forward offset of the seat, rider scale.
designs={"zebra-2":("Tempo",.98,-.08,.94),"elephant-african-bush":("Tuba",.66,-.27,.81),
         "bull":("Bell",1.17,-.17,.86)}

def orthogonal(m):
    t,q,_=Matrix(m.tolist()).decompose()
    return Matrix.Translation(t)@q.to_matrix().to_4x4()

def texture(src,tindex,label):
    doc=src.doc
    im=doc["images"][doc["textures"][tindex]["source"]]
    view=doc["bufferViews"][im["bufferView"]]
    filename=label+".png"
    start=view.get("byteOffset",0)
    (textures/filename).write_bytes(src.bin[start:start+view["byteLength"]])
    return filename

def build(key):
    label,scale,seat_x,rider_scale=designs[key]
    src=Scene(out/"Source"/(key+".glb"))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc=bpy.context.scene
    sc.render.fps=24
    sc.unit_settings.system="METRIC"
    bind=src.world(None,0)
    axes=np.eye(4)[[2,0,1,3]]
    axes[:3,:]*=scale
    mesh_nodes=[i for i,node in enumerate(src.nodes) if "skin" in node and "mesh" in node]
    # Keep all separately skinned pieces on the same moving rig.
    biggest=max(mesh_nodes,key=lambda i:len(src.posed(i,bind)))
    all_mesh=[];bone_map={};mats={};extras={};record={}
    def markpoints(w):
        pts=(axes[:3,:3]@src.posed(biggest,w).T).T
        nose=pts[pts[:,0].argmax()].copy()
        nose[1]=0.
        center=pts[(np.abs(pts[:,0]-seat_x)<.27)&(np.abs(pts[:,1])<.42)]
        if not len(center): center=pts[np.argsort(abs(pts[:,0]-seat_x))[:16]]
        z=float(np.percentile(center[:,2],95))
        seat=np.array((seat_x,0.,z+.02))
        markers={"PhotoNose":nose,"EventSeat":seat}
        for i,(front,side) in enumerate(((1,1),(1,-1),(-1,1),(-1,-1))):
            sidepts=pts[((pts[:,0]-seat_x)*front>=0)&(pts[:,1]*side>=0)]
            if len(sidepts):
                markers["EventFoot"+str(i)]=sidepts[sidepts[:,2].argmin()].copy()
            else:markers["EventFoot"+str(i)]=np.array((seat_x,0.,0.))
        return markers
    for idxnode in mesh_nodes:
        node=src.nodes[idxnode];skin=src.doc["skins"][node["skin"]]
        ids=skin["joints"]
        ib=src.access(skin["inverseBindMatrices"]).reshape((-1,4,4)).transpose(0,2,1)
        coord=axes@bind[ids[0]]@ib[0]
        for pi,prim in enumerate(src.doc["meshes"][node["mesh"]]["primitives"]):
            attr=prim["attributes"];pos=src.access(attr["POSITION"])
            weights=src.access(attr["WEIGHTS_0"]);joints=src.access(attr["JOINTS_0"])
            used=sorted(set(int(x) for x in joints[weights>0]))
            vertices=(coord@np.c_[pos,np.ones(len(pos))].T).T[:,:3]
            mesh=bpy.data.meshes.new("Skin"+str(idxnode)+"_"+str(pi))
            mesh.from_pydata(vertices.tolist(),[],src.access(prim["indices"]).reshape(-1,3).tolist())
            mesh.update();o=bpy.data.objects.new(mesh.name,mesh);sc.collection.objects.link(o);all_mesh.append(o)
            uv=mesh.uv_layers.new(name="UVMap")
            coords=src.access(attr["TEXCOORD_0"])
            for loop in mesh.loops:
                u,v=coords[loop.vertex_index];uv.data[loop.index].uv=(u,1-v)
            for poly in mesh.polygons:poly.use_smooth=True
            mi=prim["material"];matname=f"M_{label}_{mi:02d}"
            if matname not in mats:
                d=src.doc["materials"][mi];mat=bpy.data.materials.new(matname)
                mats[matname]=mat
                mt=dict(base=texture(src,d["pbrMetallicRoughness"]["baseColorTexture"]["index"],label+f"_{mi}_Coat"),masked=d.get("alphaMode")=="MASK")
                if "normalTexture" in d:mt["normal"]=texture(src,d["normalTexture"]["index"],label+f"_{mi}_Normal")
                record[matname]=mt
            mesh.materials.append(mats[matname])
            for j in used:
                n=ids[j];name=f"Joint{n:03d}"
                if n not in bone_map:
                    rest=orthogonal(coord@np.linalg.inv(ib[j]))
                    correction=ib[j]@np.linalg.inv(coord)@np.asarray(rest)
                    bone_map[n]=(name,rest,correction)
                group=o.vertex_groups.new(name=name)
                vi,slots=np.where((joints==j)&(weights>0))
                for v,s in zip(vi,slots):group.add([int(v)],float(weights[v,s]),"REPLACE")
    bones={};parents={}
    for n,(name,rest,_) in bone_map.items():
        par=src.parents.get(n)
        while par is not None and par not in bone_map:par=src.parents.get(par)
        parents[name]=bone_map[par][0] if par is not None else "Root"
        bones[name]=rest
    for mk,at in markpoints(src.world("idle",0)).items():
        bones[mk]=Matrix.Translation(at);parents[mk]="Root"
    rig=bpy.data.objects.new(label+"Rig",bpy.data.armatures.new(label+"Bones"))
    sc.collection.objects.link(rig);bpy.context.view_layer.objects.active=rig;rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    root=rig.data.edit_bones.new("Root");root.head=(0,0,0);root.tail=(0,.15,0)
    for name,mat in bones.items():
        b=rig.data.edit_bones.new(name);b.head=(0,0,0);b.tail=(0,.1,0);b.matrix=mat;b.length=.1
    for name,par in parents.items():rig.data.edit_bones[name].parent=rig.data.edit_bones[par]
    bpy.ops.object.mode_set(mode="OBJECT")
    rest={b.name:b.matrix_local.copy() for b in rig.data.bones}
    for o in all_mesh:
        o.parent=rig;m=o.modifiers.new("Weighted skin","ARMATURE");m.object=rig
    rig.animation_data_create()
    def export(name,action=None,end=1):
        bpy.ops.object.select_all(action="DESELECT");bpy.context.view_layer.objects.active=rig
        rig.select_set(True)
        for o in all_mesh:o.select_set(True)
        rig.animation_data.action=action
        for pb in rig.pose.bones:pb.matrix_basis=Matrix.Identity(4)
        sc.frame_start=0;sc.frame_end=end;sc.frame_set(0)
        bpy.ops.export_scene.fbx(filepath=str(out/(label+name+".fbx")),use_selection=True,axis_forward="-Y",
            axis_up="Z",apply_unit_scale=True,apply_scale_options="FBX_SCALE_UNITS",add_leaf_bones=False,
            bake_anim=bool(action),bake_anim_use_all_actions=False,bake_anim_use_nla_strips=False,
            bake_anim_step=1.,bake_anim_simplify_factor=0,path_mode="RELATIVE")
    export("")
    contacts=[];lows=[]
    for clip,suffix in [("idle","Idle"),("run","Run")]:
        duration=src.duration(clip);frames=max(8,round(duration*24))
        action=bpy.data.actions.new(label+suffix);rig.animation_data.action=action;prev={}
        for frame in range(frames+1):
            w=src.world(clip,duration*frame/frames)
            posed={name:Matrix((axes@w[n]@corr).tolist()) for n,(name,_,corr) in bone_map.items()}
            markers=markpoints(w)
            if clip=="run" and frame<frames:lows.append([markers["EventFoot"+str(i)][2] for i in range(4)])
            posed.update({mk:Matrix.Translation(at) for mk,at in markers.items()})
            posed["Root"]=Matrix.Identity(4)
            for name,par in parents.items():
                pb=rig.pose.bones[name]
                loc,rot,size=(rest[name].inverted_safe()@rest[par]@posed[par].inverted_safe()@posed[name]).decompose()
                if name in prev:rot.make_compatible(prev[name])
                prev[name]=rot.copy()
                pb.location=loc;pb.rotation_quaternion=rot;pb.scale=size
                for ch in ("location","rotation_quaternion","scale"):pb.keyframe_insert(ch,frame=frame,group=name)
        for curve in action.fcurves:
            for pt in curve.keyframe_points:pt.interpolation="LINEAR"
        export(suffix,action,frames)
    print("EVENT_FBX",label,len(bones),flush=True)
    idle=markpoints(src.world("idle",0))
    for curve in np.array(lows).T:
        near=(curve<=min(curve)+.025)
        down=[i for i,x in enumerate(near) if x and not near[(i-1)%len(near)]]
        contacts.append(round((down[0] if down else int(curve.argmin()))/len(curve),5))
    return dict(key=key,label=label,materials=record,riderScale=rider_scale,contacts=contacts,
        seat=[round(float(v)*100,2) for v in idle["EventSeat"]],nose=[round(float(v)*100,2) for v in idle["PhotoNose"]])

result=[build(k) for k in designs]
(out/"bindings.json").write_text(json.dumps(result,indent=2)+"\n",encoding="utf8")
