"""Build and measure entrant 3's carrot performance with Blender 3.3 LTS.

Run from the project with Blender -b -t 4 -P Scripts/build_carrot_action.py.
The source rig is opened read-only. The clips keep its original 14-frame gait.
"""
from pathlib import Path
import json
import math
import bpy
from mathutils import Matrix, Quaternion, Vector

ROOT = Path(__file__).resolve().parents[1]
RIG = ROOT / "ArtSource" / "RigLab"
PROPS = ROOT / "ArtSource" / "Props"
REVIEW = ROOT / "Docs" / "ArtReview" / "CarrotAction"
PROPS.mkdir(exist_ok=True)
REVIEW.mkdir(parents=True, exist_ok=True)
F = Vector((1, 0, 0))
R = Vector((0, -1, 0))
U = Vector((0, 0, 1))
N = 98
ROD = 1.12
CORD = .48
VEG = .235
BITE = .46
palette = {
    "CarrotWood": [.249,.121,.040,.60,0],
    "CarrotGrip": [.063,.032,.018,.75,0],
    "CarrotBrass": [.55,.34,.105,.29,.77],
    "CarrotTwine": [.63,.52,.30,.95,0],
    "CarrotPeel": [.90,.193,.018,.68,0],
    "CarrotRidge": [.59,.10,.012,.78,0],
    "CarrotLeaf": [.07,.29,.04,.75,0],
    "CarrotStem": [.17,.38,.075,.66,0],
}


def ease(a,b,t):
    x=max(0.,min(1.,(t-a)/(b-a)))
    return x*x*(3.-2.*x)


def bell(a,b,c,d,t):
    return ease(a,b,t)*(1.-ease(c,d,t))


def adjust(mats,rig,name,rotation):
    pivot=mats[name].translation
    delta=Matrix.Translation(pivot)@rotation@Matrix.Translation(-pivot)
    for bone in [rig.pose.bones[name],*rig.pose.bones[name].children_recursive]:
        mats[bone.name]=delta@mats[bone.name]


def turn(mats,rig,name,axis,angle):
    adjust(mats,rig,name,Matrix.Rotation(angle,4,axis))


def arm_reach(mats,rig,side,amount,direction,elbow_pole,target=None):
    arm,elbow,wrist=("arm_"+side,"forearm_"+side,"hand_"+side)
    a,b,c=[mats[n].translation.copy() for n in (arm,elbow,wrist)]
    l1,l2=(b-a).length,(c-b).length
    dest=c.lerp(target if target is not None else a+direction.normalized()*(l1+l2-.016),amount)
    axis=(dest-a).normalized()
    dist=min(l1+l2-.002,max(abs(l1-l2)+.002,(dest-a).length))
    along=(l1*l1-l2*l2+dist*dist)/(2.*dist)
    side=elbow_pole-axis.dot(elbow_pole)*axis
    new_elbow=a+axis*along+side.normalized()*math.sqrt(max(0.,l1*l1-along*along))
    for parent,child,desired in ((arm,elbow,new_elbow),(elbow,wrist,a+axis*dist)):
        origin=mats[parent].translation
        current=mats[child].translation-origin
        rotation=current.rotation_difference(desired-origin).to_matrix().to_4x4()
        adjust(mats,rig,parent,rotation)


def performed(h,horse,r,rider,t):
    head_start=h["Horse_Head"].copy()
    handoff=(r["hand_L"].translation+r["hand_R"].translation)*.5-F*.06
    rein_base=r["ReinGrip_R"].copy()
    bit_base=r["BitAnchor"].translation.copy()
    point=bell(.10,.35,.50,.69,t)
    reach=bell(.21,.455,.49,.63,t)
    chew=bell(.46,.51,.68,.75,t)*math.sin((t-.46)*math.tau*13)
    perk=bell(.10,.25,.66,.87,t)
    for prefix in ("","Mane_"):
        for name,axis,angle in (("Horse_Neck","Y",.070*reach),
                                ("Horse_Neck_1","Y",.064*reach),
                                ("Horse_Neck_2","Y",.073*reach),
                                ("Horse_Head","Y",-.194*reach+.036*chew),
                                ("Horse_Head","Z",-.082*reach+.020*chew)):
            turn(h,horse,prefix+name,axis,angle)
        for side,sign in (("L",1),("R",-1)):
            turn(h,horse,prefix+"Horse_ear_"+side,"Y",.29*perk)
            turn(h,horse,prefix+"Horse_ear_"+side,"Z",-sign*.17*perk)
    r["BitAnchor"]=h["Horse_Head"]@head_start.inverted_safe()@r["BitAnchor"]
    offer=bell(.03,.25,.54,.86,t)
    examine=bell(.57,.74,.83,.98,t)
    turn(r,rider,"chest","Z",-.12*offer-.16*examine)
    turn(r,rider,"chest","Y",.09*point-.17*examine)
    turn(r,rider,"neck","Z",-.14*offer-.48*examine)
    turn(r,rider,"neck","Y",.22*examine)
    if offer or examine:
        direction=Vector((.92,-.36,.36)).lerp(Vector((.68,-.58,.54)),examine)
        arm_reach(r,rider,"R",max(offer,examine),direction,Vector((-.35,-.8,-.4)))
    transfer=max(bell(.0,.055,.098,.18,t),bell(.83,.907,.946,1.,t))
    if transfer:
        for side,sign in (("R",-1),("L",1)):
            arm_reach(r,rider,side,transfer,F,Vector((-.4,sign*.73,-.3)),handoff+Vector((0,sign*.012,0)))
    # Both hands meet at the handover. The retained left glove holds both
    # rein ends during the offer and gives the right one back in recovery.
    r["ReinGrip_L"]=r["hand_L"].copy()
    held_by_left=bell(.055,.098,.907,.946,t)
    grip=r["hand_R"].translation.lerp(r["hand_L"].translation,held_by_left)
    # Mirroring the left wrist rotation folds the right rein back on itself.
    # Parallel-transport its normal grip frame along the new tension direction.
    parallel=(rein_base.translation-bit_base).rotation_difference(grip-r["BitAnchor"].translation)
    r["ReinGrip_R"]=parallel.to_matrix().to_4x4()@rein_base
    r["ReinGrip_R"].translation=grip


def sample_base(rig,action,frame):
    rig.animation_data.action=action
    phase=frame%14
    bpy.context.scene.frame_set(int(phase),subframe=phase-int(phase))
    return {p.name:p.matrix.copy() for p in rig.pose.bones}


def write_pose(rig,mats,clip,frame,previous):
    rig.animation_data.action=clip
    for p in rig.pose.bones:
        parent=p.parent
        inv=p.bone.matrix_local.inverted_safe()
        local=inv@parent.bone.matrix_local@mats[parent.name].inverted_safe()@mats[p.name] if parent else inv@mats[p.name]
        loc,rot,scale=local.decompose()
        if p.name in previous:rot.make_compatible(previous[p.name])
        previous[p.name]=rot.copy()
        p.location=loc
        p.rotation_quaternion=rot
        p.scale=scale
        for component in ("location","rotation_quaternion","scale"):
            p.keyframe_insert(component,frame=frame,group=p.name)


def curve_export(rig,action):
    for fc in action.fcurves:
        for k in fc.keyframe_points:k.interpolation='LINEAR'
        fc.update()
    bpy.ops.object.select_all(action="DESELECT")
    rig.animation_data.action=action
    bpy.context.view_layer.objects.active=rig
    rig.select_set(True)
    for obj in rig.children:
        if obj.type=="MESH":obj.select_set(True)
    sc=bpy.context.scene
    sc.frame_start=0;sc.frame_end=N;sc.frame_set(0)
    bpy.ops.export_scene.fbx(filepath=str(RIG/(action.name+".fbx")),use_selection=True,
                             axis_forward="-Y",axis_up="Z",apply_unit_scale=True,
                             apply_scale_options="FBX_SCALE_UNITS",add_leaf_bones=False,
                             bake_anim_use_all_actions=False,bake_anim_use_nla_strips=False,
                             bake_anim_step=.5,bake_anim_simplify_factor=0,path_mode="RELATIVE")


class Geometry:
    def __init__(self,name):
        self.name=name
        self.slots=[]
        self.faces=[]

    def face(self,material,points):
        if material not in self.slots:self.slots.append(material)
        p=[Vector(v) for v in points]
        axis=(p[1]-p[0]).normalized()
        normal=(p[1]-p[0]).cross(p[2]-p[0]).normalized()
        if normal.length<.5:raise ValueError(f"Degenerate {self.name} polygon")
        across=normal.cross(axis)
        self.faces.append([self.slots.index(material)]+[
            [round(v,6) for v in (*pt,pt.dot(axis),pt.dot(across))] for pt in p])

    def rings(self,rings,materials):
        count=len(rings[0])
        for j in range(len(rings)-1):
            for i in range(count):
                k=(i+1)%count
                self.face(materials[j],[rings[j][i],rings[j][k],rings[j+1][k],rings[j+1][i]])
        self.face(materials[0],rings[0][::-1])
        self.face(materials[-1],rings[-1])

    def round(self,profile,slot,n=12):
        rings=[]
        for x,y,z,radius in profile:
            rings.append([Vector((x,y+radius*math.cos(i*math.tau/n),z+radius*math.sin(i*math.tau/n))) for i in range(n)])
        self.rings(rings,[slot]*(len(rings)-1))

    def save(self):
        (PROPS/(self.name+".json")).write_text(json.dumps({"materials":self.slots,"faces":self.faces},separators=(",",":")),"utf8")


def build_geometry():
    rod=Geometry("CarrotRod")
    rod.round([(x,0,0,r) for x,r in ((-.065,.013),(-.056,.017),(.14,.014),(.63,.010),(1.02,.006),(ROD,.004))],"CarrotWood")
    for j in range(14):
        x=-.054+j*.0097
        rod.round([(x,0,0,.015),(x+.003,0,0,.0185),(x+.0065,0,0,.0185),(x+.009,0,0,.015)],"CarrotGrip")
    for x,r in ((-.055,.019),(.089,.016),(.101,.015),(.63,.011),(ROD-.015,.008)):
        rod.round([(x,0,0,r),(x+.008,0,0,r)],"CarrotBrass")
    rod.save()
    cord=Geometry("CarrotCord")
    cord.round([(0,0,0,.0029),(CORD,0,0,.0026)],"CarrotTwine",8)
    for x in (.002,CORD-.009):
        cord.round([(x,0,0,.003),(x+.002,0,0,.006),(x+.006,0,0,.005),(x+.007,0,0,.003)],"CarrotTwine",8)
    cord.save()
    veg=Geometry("CarrotRoot")
    profile=[(0,.0195),(.007,.033),(.017,.039),(.031,.040),(.043,.0388),(.070,.0375),(.072,.0363),(.074,.0370),(.10,.0325),(.127,.027),(.145,.0235),(.147,.0221),(.15,.0223),(.177,.017),(.200,.010),(.216,.005),(.228,.002),(.235,.0007)]
    rings=[]
    n=18
    for j,(x,rad) in enumerate(profile):
        pts=[]
        for i in range(n):
            theta=math.tau*i/n
            organic=rad*(1+.049*math.cos(3*theta+.34)+.024*math.sin(5*theta+x*22))
            bend=math.sin(math.pi*x/VEG)
            pts.append(Vector((x,organic*math.cos(theta)+.008*bend,organic*math.sin(theta)-.009*bend*bend)))
        rings.append(pts)
    veg.rings(rings,["CarrotRidge" if j in (5,10) else "CarrotPeel" for j in range(len(rings)-1)])
    for branch in range(7):
        phi=branch*math.tau/7+.16
        radial=Vector((0,math.cos(phi),math.sin(phi)))
        sideways=Vector((0,-math.sin(phi),math.cos(phi)))
        spread=.035+.012*(branch%3)
        length=.075+.016*(branch%4)
        def rachis(f):return -F*length*f+radial*(.006+spread*f*f)+U*.012*math.sin(f*math.pi)
        for j in range(4):
            a,b=rachis(j/4),rachis((j+1)/4)
            w=sideways*(.0028-.00036*j)
            veg.face("CarrotStem",[a-w,b-w,b+w,a+w])
            veg.face("CarrotStem",[a+w,b+w,b-w,a-w])
        for j in range(1,6):
            f=j/7
            for sign in (-1,1):
                p=rachis(f)
                tip=rachis(f+.16)+sideways*sign*(.020*(1-.55*f))
                mid=p.lerp(tip,.47)+radial*.0025
                w=radial*(.0037*(1-.44*f))
                pts=[p,mid+w,tip,mid-w]
                veg.face("CarrotLeaf",pts)
                veg.face("CarrotLeaf",pts[::-1])
    veg.save()
    (PROPS/"CarrotPalette.json").write_text(json.dumps(palette,indent=2),"utf8")
    return rod,cord,veg


def face_lip(rig):
    point=lambda b:(rig.matrix_world@rig.pose.bones[b].matrix).translation
    nose=point("PhotoNose")
    f=(nose-point("Horse_Head")).normalized()
    r=point("Horse_ear_R")-point("Horse_ear_L")
    r=(r-f*r.dot(f)).normalized()
    up=r.cross(f).normalized()
    if up.z<0:up=-up
    # A right-side surface vertex on the lower muzzle, measured in head axes.
    return nose-f*.0023+r*.0339-up*.0524


def prop_pose(hand,mouth,t):
    """Same two-segment line solve as UDerbyCarrotProp::Apply, in metres."""
    bite_axis=(-F*.83+R*.03-U*.55).normalized()
    park_axis=(-F*.16-R*.05-U*.99).normalized()
    offer=bell(.04,.405,.53,.89,t)
    park=hand+F*.70+R*.25-U*.13
    crown_hit=mouth-bite_axis*VEG
    stand_off=1-ease(.25,BITE,t)
    crown=park.lerp(crown_hit+F*.115*stand_off+U*.025*stand_off,offer)
    axis=park_axis.lerp(bite_axis,offer).normalized()
    span=crown-hand
    dist=max(ROD-CORD+.001,min(ROD+CORD-.001,span.length))
    direct=span.normalized()
    guide=U+R*.15
    branch=(guide-direct*guide.dot(direct)).normalized()
    along=(ROD*ROD-CORD*CORD+dist*dist)/(2*dist)
    tip=hand+direct*along+branch*math.sqrt(max(0.,ROD*ROD-along*along))
    # Once the vegetable leaves the knot the empty cord drops and recoils.
    if t>=BITE:
        free=(F*.11+R*.10-U).normalized()
        direction=(crown-tip).normalized().lerp(free,ease(BITE,.58,t)).normalized()
        cord_end=tip+direction*CORD
    else:
        cord_end=crown
    if t>=BITE:
        scale=1-ease(.50,.72,t)
        axis=(bite_axis+U*.085*math.sin((t-BITE)*math.tau*13)).normalized()
        pos=mouth-axis*(VEG*scale)
    else:
        scale=1.
        pos=crown
    return hand,tip,cord_end,pos,axis,scale,mouth


def set_prop_objects(objs,pose):
    hand,tip,cord_end,crown,axis,scale,_=pose
    def align(obj,start,direction,stretch):
        obj.location=start
        obj.rotation_mode="QUATERNION"
        obj.rotation_quaternion=direction.to_track_quat("X","Z")
        obj.scale=stretch
    align(objs[0],hand,tip-hand,((tip-hand).length/ROD,1,1))
    align(objs[1],tip,cord_end-tip,((cord_end-tip).length/CORD,1,1))
    align(objs[2],crown,axis,(scale,scale,scale))
    objs[2].hide_render=scale<.002


def make_object(geometry):
    verts=[];faces=[]
    for _,*coords in geometry.faces:
        faces.append(tuple(range(len(verts),len(verts)+len(coords))))
        verts.extend(c[:3] for c in coords)
    mesh=bpy.data.meshes.new(geometry.name)
    mesh.from_pydata(verts,[],faces)
    mesh.update()
    for slot in geometry.slots:
        mat=bpy.data.materials.get(slot)
        if not mat:
            color=palette[slot]
            mat=bpy.data.materials.new(slot);mat.diffuse_color=(*color[:3],1)
            mat.use_nodes=True
            bs=mat.node_tree.nodes.get("Principled BSDF")
            bs.inputs["Base Color"].default_value=(*color[:3],1)
            bs.inputs["Roughness"].default_value=color[3];bs.inputs["Metallic"].default_value=color[4]
        mesh.materials.append(mat)
    for poly,rec in zip(mesh.polygons,geometry.faces):poly.material_index=rec[0]
    obj=bpy.data.objects.new(geometry.name,mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def main():
    bpy.ops.wm.open_mainfile(filepath=str(RIG/"RigLab.blend"))
    sc=bpy.context.scene
    horse=bpy.data.objects["HorseRig"];rider=bpy.data.objects["RiderRig"]
    hb=bpy.data.actions["HorseGallop"];rb=bpy.data.actions["RiderGallop"]
    hc=bpy.data.actions.new("HorseCarrot");rc=bpy.data.actions.new("RiderCarrot")
    hc.use_fake_user=rc.use_fake_user=True
    hp={};rp={};leg_error=0.;hand_motion=0.;nose_motion=0.
    for half in range(2*N+1):
        frame=half/2
        t=frame/N
        h=sample_base(horse,hb,frame)
        r=sample_base(rider,rb,frame)
        original_hand=r["hand_R"].translation.copy()
        original_nose=h["PhotoNose"].translation.copy()
        feet={b:m.copy() for b,m in h.items() if "hoof" in b.lower()}
        performed(h,horse,r,rider,t)
        leg_error=max(leg_error,max((h[b].translation-m.translation).length for b,m in feet.items()))
        hand_motion=max(hand_motion,(r["hand_R"].translation-original_hand).length)
        nose_motion=max(nose_motion,(h["PhotoNose"].translation-original_nose).length)
        write_pose(horse,h,hc,frame,hp);write_pose(rider,r,rc,frame,rp)
    curve_export(horse,hc);curve_export(rider,rc)
    hpgeom=build_geometry()
    objs=[make_object(g) for g in hpgeom]
    horse.animation_data.action=hc;rider.animation_data.action=rc
    # Capture source poses before reading back the independently exported clips.
    keys=(0,12,30,45.08,54,63,77,98)
    refs={}
    for frame in keys:
        sc.frame_set(int(frame),subframe=frame%1)
        refs[frame]={b:(rig.matrix_world@rig.pose.bones[b].matrix).translation.copy()
          for rig,bones in ((horse,("PhotoNose","Horse_Head","Horse_Hoof_L","Horse_Hoof_back_R")),
                            (rider,("hand_R","hand_L","CameraEye","BitAnchor"))) for b in bones}
    # Keep the originals for review renders; temporary imported rigs stay hidden after measurement.
    imported={}
    for role in ("Horse","Rider"):
        before=set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=str(RIG/(role+"Carrot.fbx")),use_image_search=False,anim_offset=1)
        added=set(bpy.data.objects)-before
        rig=next(o for o in added if o.type=="ARMATURE")
        imported[role]=(rig,added)
    max_error=0.
    for frame,row in refs.items():
        sc.frame_set(int(frame)+1,subframe=frame%1)
        for b,pos in row.items():
            rig=imported["Horse" if b.startswith("Horse_") or b=="PhotoNose" else "Rider"][0]
            sample=(rig.matrix_world@rig.pose.bones[b].matrix).translation
            max_error=max(max_error,(sample-pos).length)
    for _,added in imported.values():
        for o in added:bpy.data.objects.remove(o,do_unlink=True)
    for material in bpy.data.materials:
        if material.use_nodes:
            for node in material.node_tree.nodes:
                if node.type=='TEX_IMAGE' and node.image:
                    candidate=RIG/"Textures"/Path(bpy.path.abspath(node.image.filepath)).name
                    if candidate.exists():node.image.filepath=str(candidate)
                    if material.name=="horse_brown" and "horse_brown" in node.image.name:
                        node.image=bpy.data.images.load(str(RIG/"Textures"/"horse_cherrybay.png"),check_existing=True)
            if material.name in ("Silks","SaddleCloth"):
                bs=material.node_tree.nodes.get("Principled BSDF")
                old=bs.inputs["Base Color"].links[0].from_socket
                gray=material.node_tree.nodes.new("ShaderNodeRGBToBW")
                tint=material.node_tree.nodes.new("ShaderNodeMixRGB")
                tint.blend_type="MULTIPLY";tint.inputs[0].default_value=1
                tint.inputs[2].default_value=(.205,1.19,.39,1)
                material.node_tree.links.new(old,gray.inputs[0])
                material.node_tree.links.new(gray.outputs[0],tint.inputs[1])
                material.node_tree.links.new(tint.outputs[0],bs.inputs["Base Color"])
    sc.world=bpy.data.worlds.new("Carrot arena daylight")
    sc.world.use_nodes=True
    env=sc.world.node_tree.nodes.new("ShaderNodeTexEnvironment")
    env.image=bpy.data.images.load(str(ROOT/"ArtSource"/"Daylight"/"KloppenheimDay.hdr"))
    bg=sc.world.node_tree.nodes.get("Background")
    sc.world.node_tree.links.new(env.outputs["Color"],bg.inputs["Color"])
    bg.inputs["Strength"].default_value=.85
    # Hide horizon detail from camera rays while retaining scene illumination.
    path=sc.world.node_tree.nodes.new("ShaderNodeLightPath")
    plain=sc.world.node_tree.nodes.new("ShaderNodeBackground")
    plain.inputs["Color"].default_value=(.12,.18,.17,1)
    mix=sc.world.node_tree.nodes.new("ShaderNodeMixShader")
    sc.world.node_tree.links.new(path.outputs["Is Camera Ray"],mix.inputs[0])
    sc.world.node_tree.links.new(bg.outputs[0],mix.inputs[1]);sc.world.node_tree.links.new(plain.outputs[0],mix.inputs[2])
    sc.world.node_tree.links.new(mix.outputs[0],sc.world.node_tree.nodes.get("World Output").inputs[0])
    bpy.ops.object.light_add(type="AREA",location=(2.5,-3,4.2))
    area=bpy.context.object;area.data.energy=360;area.data.shape="DISK";area.data.size=3.5
    area.rotation_euler=(Vector((.8,0,1.7))-area.location).to_track_quat("-Z","Y").to_euler()
    bpy.ops.object.camera_add(location=(2.1,-5,2.55));cam=bpy.context.object
    focus=Vector((.90,-.02,1.75));cam.rotation_euler=(focus-cam.location).to_track_quat("-Z","Y").to_euler()
    cam.data.type="ORTHO";cam.data.ortho_scale=2.47;sc.camera=cam
    sc.render.engine="CYCLES";sc.cycles.samples=8;sc.cycles.use_denoising=True
    sc.render.resolution_x=800;sc.render.resolution_y=490;sc.render.resolution_percentage=100
    sc.render.image_settings.file_format="PNG"
    for frame,name in ((16,"01-present"),(45.08,"02-bite"),(57,"03-chew"),(75,"04-empty-stick")):
        sc.frame_set(int(frame),subframe=frame%1)
        hand=rider.pose.bones["hand_R"].matrix.translation
        p=prop_pose(hand,face_lip(horse),frame/N);set_prop_objects(objs,p)
        sc.render.filepath=str(REVIEW/(name+".png"));bpy.ops.render.render(write_still=True)
    deviations=[]
    for frame in range(99):
        sc.frame_set(frame)
        p=prop_pose(rider.pose.bones["hand_R"].matrix.translation,face_lip(horse),frame/N)
        hand,tip,end,crown,axis,scale,mouth=p
        deviations.append(abs((tip-hand).length-ROD))
        if frame/N<BITE:deviations.append(abs((end-tip).length-CORD))
    sc.frame_set(45,subframe=.08)
    p=prop_pose(rider.pose.bones["hand_R"].matrix.translation,face_lip(horse),BITE)
    gap=(p[3]+p[4]*(VEG*p[5])-p[6]).length
    skin=bpy.data.objects["Tessalian_horse"].evaluated_get(bpy.context.evaluated_depsgraph_get())
    skin_gap=min((skin.matrix_world@v.co-p[6]).length for v in skin.data.vertices)
    report={"fps":24,"intervals":98,"biteAlpha":BITE,"sourcePoses":197,"reimportSamples":len(keys),
        "maxFbxJointDifferenceM":max_error,"maxLegDeviationFromGallopM":leg_error,"maxHandMotionM":hand_motion,
        "maxNoseMotionM":nose_motion,"maxFixedLengthDeviationM":max(deviations),"nominalCarrotTipToLipMarkerAtBiteM":gap,
        "lipToClosestSkinVertexAtBiteM":skin_gap,
        "note":"Blender measurements. Lip calibrated to the right lower muzzle surface in the animated head frame; the rig has no articulated jaw."}
    (REVIEW/"measurements.json").write_text(json.dumps(report,indent=2),"utf8")
    print("CARROT_VALIDATION",report,flush=True)
    if max_error>.015 or leg_error>.0005 or max(deviations)>.025 or gap>.002 or skin_gap>.012:
        raise RuntimeError("Carrot action exceeds import/contact tolerance")


if __name__=="__main__":
    main()
