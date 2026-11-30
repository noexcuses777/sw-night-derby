"""Author the attaché case and trackside flag actions. Run with Blender 3.3.21 -b -P."""
from pathlib import Path
import json
import math
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector

ROOT = Path(__file__).resolve().parents[1]
LAB = ROOT / "ArtSource/RigLab"
PROPS = ROOT / "ArtSource/Props"
REVIEW = ROOT / "Docs/ArtReview/PropActions"
PROPS.mkdir(parents=True, exist_ok=True)
REVIEW.mkdir(parents=True, exist_ok=True)
review_only="--review-only" in sys.argv
keep_clips=review_only or "--keep-clips" in sys.argv
bpy.ops.wm.open_mainfile(filepath=str(LAB / "RigLab.blend"))
bpy.context.preferences.filepaths.save_version = 0
scene = bpy.context.scene
scene.render.fps = 24
rider = bpy.data.objects["RiderRig"]
horse = bpy.data.objects["HorseRig"]
base = bpy.data.actions["RiderGallop"]
horse_action = bpy.data.actions["HorseGallop"]
rider.animation_data.action = base
horse.animation_data.action = horse_action
frames = 84
TAU = math.tau
V = Vector
ZERO = V((0, 0, 0))
IDENT = Quaternion()
AX = V((1, 0, 0))
AY = V((0, 1, 0))
AZ = V((0, 0, 1))
palette = {
    "AttachLeather": [.060,.024,.014,.64,0],
    "AttachPiping": [.17,.075,.037,.54,0],
    "AttachLining": [.072,.040,.062,.92,0],
    "AttachBrass": [.54,.36,.135,.27,.79],
    "BillSheet": [.83,.78,.63,.88,0],
    "BillInk": [.075,.118,.15,.8,0],
    "ClubGreen": [.017,.19,.135,.70,0],
    "ClubCream": [.83,.80,.65,.76,0],
    "ClubSaffron": [.87,.44,.046,.66,0],
    "FlagCane": [.20,.104,.040,.66,0],
    "CapeTwill": [.015,.13,.155,.64,0],
    "CapeSeam": [.062,.29,.306,.70,0],
    "CapeBinding": [.58,.35,.145,.59,0],
}
routine_names={"papers":"RiderPapers","flag":"RiderFlag","cape":"RiderCape"}
materials = {}
for name, (red,green,blue,rough,metal) in palette.items():
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bs = m.node_tree.nodes.get("Principled BSDF")
    bs.inputs["Base Color"].default_value = (red,green,blue,1)
    bs.inputs["Roughness"].default_value = rough
    bs.inputs["Metallic"].default_value = metal
    materials[name] = m
if not review_only:(PROPS / "palette.json").write_text(json.dumps(palette,indent=2),encoding="utf8")


def ease(a,b,t):
    f = max(0,min(1,(t-a)/(b-a)))
    return f*f*(3-2*f)


def pulse(a,b,c,d,t):
    return ease(a,b,t)*(1-ease(c,d,t))


def sample(frame):
    frame %= 14
    scene.frame_set(int(frame), subframe=frame%1)
    return {b.name:b.matrix.copy() for b in rider.pose.bones}


bases = [sample(i*.5) for i in range(28)]
desc = {b.name: [b.name]+[c.name for c in b.children_recursive] for b in rider.pose.bones}
rests = {b.name:b.matrix_local.copy() for b in rider.data.bones}


def rotate_chain(m, name, q):
    p = m[name].translation
    rot = Matrix.Translation(p) @ q.to_matrix().to_4x4() @ Matrix.Translation(-p)
    for child in desc[name]:
        m[child] = rot @ m[child]


def turn(m,name,axis,angle):
    rotate_chain(m,name,Quaternion(axis,angle))


def aim(m,root,child,target):
    current = m[child].translation - m[root].translation
    direction = target-m[root].translation
    if direction.length > 1.e-6:
        rotate_chain(m,root,current.normalized().rotation_difference(direction.normalized()))


def place_hand(m,target,side):
    """Reach a point with the elbow biased outside the horse, preserving both bone lengths."""
    arm,fore,hand = ("arm_"+side,"forearm_"+side,"hand_"+side)
    a,b,c = (m[n].translation.copy() for n in (arm,fore,hand))
    upper,lower = (b-a).length,(c-b).length
    u = (target-a).normalized()
    dist = max(abs(upper-lower)+.002,min((target-a).length,upper+lower-.002))
    elbow = (b-a).lerp(V((-.11,-.19 if side=="R" else .19,-.12)),.63)
    elbow -= u*elbow.dot(u)
    if elbow.length<.005:
        elbow = u.cross(AZ)
    along = (upper*upper-lower*lower+dist*dist)/(2*dist)
    bent = math.sqrt(max(0,upper*upper-along*along))
    bendpoint = a + u*along + elbow.normalized()*bent
    aim(m,arm,fore,bendpoint)
    aim(m,fore,hand,a+dist*u)


def performed(name,m,t):
    hip=m["hip"].translation.copy()
    right=m["hand_R"].translation.copy()
    left=m["hand_L"].translation.copy()
    if name=="papers":
        reach=pulse(.08,.23,.78,.94,t)
        snatch=pulse(.28,.45,.60,.75,t)
        turn(m,"spine1",AX,-.12*reach)
        turn(m,"neck",AZ,-.79*reach)
        turn(m,"neck",AY,.26*reach-.4*snatch)
        latch=hip+V((.13,-.39,.15))
        flying=hip+V((.19-.18*math.sin(t*11),-.53,.52))
        goal=latch.lerp(flying,snatch)
        if reach>0:
            place_hand(m,right.lerp(goal,reach),"R")
    elif name=="flag":
        reach=pulse(.035,.16,.86,.965,t)
        raised=pulse(.14,.34,.69,.86,t)
        covered=pulse(.38,.52,.62,.79,t)
        turn(m,"chest",AY,-.19*raised)
        turn(m,"neck",AZ,.44*covered)
        turn(m,"neck",AY,-.22*covered)
        dock=hip+V((.16,-.34,.08))
        high=hip+V((.45,-.29+.19*covered,.63-.19*covered+.022*math.sin(t*32)))
        if reach>0:
            place_hand(m,right.lerp(dock.lerp(high,raised),reach),"R")
    else:
        pull=pulse(.20,.405,.60,.82,t)
        reach=pulse(.31,.56,.785,.94,t)
        fold=pulse(.54,.72,.78,.90,t)
        turn(m,"spine1",AY,-.36*pull)
        turn(m,"neck",AZ,-.65*reach)
        turn(m,"neck",AY,.21*reach)
        reach_to=m["neck"].translation+V((-.16-.15*fold,-.22,.019-.22*fold))
        if reach>0:place_hand(m,right.lerp(reach_to,reach),"R")
        reach=max(pull,reach)
    if reach>0:
        place_hand(m,left,"L")
        # The planted glove controls the left rein. A rearward pull can bring
        # the original grip just beyond the arm's reach during the cape beat.
        m["ReinGrip_L"]=m["hand_L"].copy()
    return m


def writer(label):
    action=bpy.data.actions.new(label)
    action.use_fake_user=True
    rider.animation_data.action=action
    previous={}
    residual=0.
    for tick in range(2*frames+1):
        f=tick*.5
        ref=bases[tick%28]
        mode=next(k for k,v in routine_names.items() if v==label)
        pose=performed(mode,
                       {k:v.copy() for k,v in ref.items()},f/frames)
        if tick in (0,2*frames):
            for k in pose:
                residual=max(residual,(pose[k].translation-ref[k].translation).length)
        for b in rider.pose.bones:
            if not b.parent:
                continue
            p=b.parent.name
            local=rests[b.name].inverted_safe() @ rests[p] @ pose[p].inverted_safe() @ pose[b.name]
            loc,rot,scale=local.decompose()
            if b.name in previous: rot.make_compatible(previous[b.name])
            previous[b.name]=rot.copy()
            b.location=loc
            b.rotation_quaternion=rot
            b.scale=scale
            for key in ("location","rotation_quaternion","scale"):
                b.keyframe_insert(key,frame=f,group=b.name)
    for curve in action.fcurves:
        for key in curve.keyframe_points:key.interpolation="LINEAR"
    return action,residual


def export_rider(action):
    bpy.ops.object.select_all(action="DESELECT")
    rider.select_set(True)
    bpy.context.view_layer.objects.active=rider
    rider.animation_data.action=action
    for obj in rider.children:
        if obj.type=="MESH":obj.select_set(True)
    scene.frame_start=0
    scene.frame_end=frames
    scene.frame_set(0)
    temporary=LAB/(action.name+".build.fbx")
    bpy.ops.export_scene.fbx(filepath=str(temporary),use_selection=True,
        axis_forward="-Y",axis_up="Z",apply_unit_scale=True,apply_scale_options="FBX_SCALE_UNITS",
        add_leaf_bones=False,bake_anim=True,bake_anim_use_all_actions=False,
        bake_anim_use_nla_strips=False,bake_anim_step=.5,bake_anim_simplify_factor=0,path_mode="RELATIVE")
    temporary.replace(LAB/(action.name+".fbx"))


actions={}
rest_errors={}
for label in routine_names.values():
    actions[label],rest_errors[label]=writer(label)
    if not keep_clips:export_rider(actions[label])


class Shape:
    def __init__(self,name):
        self.name=name
        self.faces=[]
        self.slots=[]

    def face(self,material,vertices):
        if material not in self.slots:self.slots.append(material)
        self.faces.append((self.slots.index(material),[tuple(p) for p in vertices]))

    def slab(self,material,c,size,bevel=0):
        x,y,z=c
        a,b,h=(v/2 for v in size)
        r=min(bevel,a*.8,b*.8)
        ring=([(-a+r,-b),(a-r,-b),(a,-b+r),(a,b-r),(a-r,b),(-a+r,b),(-a,b-r),(-a,-b+r)]
              if r else [(-a,-b),(a,-b),(a,b),(-a,b)])
        low=[(x+i,y+j,z-h) for i,j in ring]
        top=[(x+i,y+j,z+h) for i,j in ring]
        self.face(material,top)
        self.face(material,list(reversed(low)))
        for i in range(len(ring)):
            j=(i+1)%len(ring)
            self.face(material,[low[i],low[j],top[j],top[i]])

    def rod(self,material,start,end,r1,r2=None,n=10):
        start,end=V(start),V(end)
        r2=r1 if r2 is None else r2
        axis=(end-start).normalized()
        u=axis.cross(AZ if abs(axis.z)<.8 else AY).normalized()
        v=axis.cross(u)
        circle=[u*math.cos(i*TAU/n)+v*math.sin(i*TAU/n) for i in range(n)]
        lo=[start+t*r1 for t in circle]
        hi=[end+t*r2 for t in circle]
        self.face(material,list(reversed(lo)));self.face(material,hi)
        for i in range(n):
            j=(i+1)%n
            self.face(material,[lo[i],lo[j],hi[j],hi[i]])

    def write(self):
        data=bpy.data.meshes.new(self.name)
        vertices=[];polys=[];lookup={};serialized=[]
        for mat,positions in self.faces:
            face=[]
            for p in positions:
                if p not in lookup:
                    lookup[p]=len(vertices);vertices.append(p)
                face.append(lookup[p])
            polys.append(face)
            serialized.append([mat]+[[round(x,6),round(-y,6),round(z,6),round(x*2,4),round((z+y)*2,4)]
                                     for x,y,z in reversed(positions)])
        data.from_pydata(vertices,[],polys);data.update()
        for name in self.slots:data.materials.append(materials[name])
        for poly,(mat,_) in zip(data.polygons,self.faces):poly.material_index=mat
        if not review_only:
            (PROPS/(self.name+".mesh.json")).write_text(json.dumps({"materials":self.slots,"faces":serialized},separators=(",",":")),encoding="utf8")
        return data


case=Shape("DispatchSatchel")
case.slab("AttachLeather",(0,0,-.013),(.395,.165,.135),.022)
case.slab("AttachPiping",(0,0,.047),(.40,.17,.012),.022)
case.slab("AttachLining",(0,0,.055),(.365,.141,.006),.017)
case.slab("BillSheet",(0,.003,.061),(.235,.118,.008),.006)
for x in (-.135,.135):
    case.slab("AttachPiping",(x,-.086,-.013),(.022,.008,.11),.002)
    case.slab("AttachBrass",(x,-.092,.023),(.030,.007,.024),.003)
    for z in (-.041,-.014):
        case.rod("AttachBrass",(x,-.09,z),(x,-.094,z),.0038)
lid=Shape("DispatchLid")
lid.slab("AttachLeather",(0,-.08,.009),(.404,.170,.026),.020)
lid.slab("AttachLining",(0,-.08,-.006),(.374,.145,.005),.013)
for x in (-.142,.142):
    lid.rod("AttachBrass",(x-.03,0,0),(x+.03,0,0),.009)
    lid.slab("AttachBrass",(x,-.160,.017),(.028,.012,.025),.003)
for x in (-.052,.052):lid.rod("AttachPiping",(x,-.084,.021),(x,-.084,.052),.008)
lid.rod("AttachLeather",(-.052,-.084,.052),(.052,-.084,.052),.011)
page=Shape("DispatchLedgerSheet")
def page_z(x,y):return .022*math.sin((x+.086)/.172*2.5)+.013*(y/.061)**2
def paperquad(mat,x1,y1,x2,y2,dz=0):
    vs=[(a,b,page_z(a,b)+dz) for a,b in ((x1,y1),(x2,y1),(x2,y2),(x1,y2))]
    page.face(mat,vs);page.face(mat,[(a,b,c-.001) for a,b,c in reversed(vs)])
for i in range(6):
    for j in range(3):
        paperquad("BillSheet",-.086+i*.172/6,-.061+j*.122/3,-.086+(i+1)*.172/6,-.061+(j+1)*.122/3)
paperquad("BillInk",-.072,.034,-.021,.044,.002)
for j in range(4):paperquad("BillInk",-.071,.016-j*.012,.05-(j%3)*.018,.018-j*.012,.002)
pole=Shape("GrandstandBaton")
pole.rod("FlagCane",(0,0,-.11),(0,0,.52),.009,.007)
pole.rod("AttachLeather",(0,0,-.09),(0,0,.04),.013)
for z in (-.105,-.078,.036,.50):pole.rod("AttachBrass",(0,0,z),(0,0,z+.012),.014)
pole.rod("AttachBrass",(0,0,.505),(0,0,.545),.012,.002)
segments=8
width=.068
strips=[]
for i in range(segments):
    s=Shape("ClubFlagPleat%02d"%i)
    # Rows of a two-sided sewn pennant, with gold piping and an ivory club chevron.
    for j in range(20):
        upper=-j*.014;lower=upper-.014
        rel=(j+.5)/20
        cheek=abs(rel-.5)*1.5
        cloth=("ClubSaffron" if j in (0,19) else
               "ClubCream" if cheek+.21 < (i+.5)/segments < cheek+.43 else "ClubGreen")
        points=[(0,0,upper),(-width-.0003,0,upper),(-width-.0003,0,lower),(0,0,lower)]
        s.face(cloth,points)
        s.face(cloth,[(x,y+.0004,z) for x,y,z in reversed(points)])
    strips.append(s)
cape_panels=[]
cape_segment_count=9
for i in range(cape_segment_count):
    panel=Shape("WindCapePanel%02d"%i)
    def point(along,column):
        u=(i+along)/cape_segment_count
        v=(column-8)/8
        breadth=.185+.048*u
        z=(.011*math.cos(v*math.pi*3)-.010*v*v)*math.sin(math.pi*along)
        return (-along,v*breadth,z)
    for col in range(16):
        for lo,hi in ((0,.5),(.5,1)):
            coords=[point(lo,col),point(lo,col+1),point(hi,col+1),point(hi,col)]
            slot="CapeBinding" if col in (0,15) or (i==8 and hi==1) else "CapeSeam" if col in (3,12) else "CapeTwill"
            panel.face(slot,coords)
            panel.face(slot,[(x,y,z-.00045) for x,y,z in reversed(coords)])
    cape_panels.append(panel)
meshdata={s.name:s.write() for s in [case,lid,page,pole,*strips,*cape_panels]}

CASE=V((.020,-.385,.045))
DOCK=V((.16,-.34,.08))
def part(mesh,loc,rot=IDENT,scale=(1,1,1),grab=0):
    return (mesh,V(loc),rot,V(scale),grab)


def sample_props(mode,t):
    if mode=="cape":
        inflate=pulse(.17,.37,.535,.78,t)
        gather=pulse(.51,.69,.78,.94,t)
        # A shared crosswind roll keeps adjoining panel edges coincident even
        # at the highest curvature. Longitudinal creases stay inside each panel.
        wind=Quaternion(AX,.56*inflate-.31*gather)
        fastening=V((-.059,-.012,-.01))
        def station(index):
            u=index/cape_segment_count
            arc=math.sin(math.pi*u)
            return V((-(.416+.365*inflate)*u,0.,
                      -.353*u+inflate*(.37*arc+.20*u)+.018*arc*inflate*math.sin(35*t-5*u)))
        rows=[]
        for i,panel in enumerate(cape_panels):
            p,n=station(i),station(i+1)
            delta=n-p
            q=wind@(-AX).rotation_difference(delta.normalized())
            width_factor=1.+.16*inflate-.32*gather
            rows.append(part(panel.name,fastening+wind@p,q,(delta.length,width_factor,1)))
        return rows
    if mode=="papers":
        open_lid=pulse(.18,.33,.65,.82,t)
        out=[part(case.name,CASE), part(lid.name,CASE+V((0,.083,.068)),Quaternion(AX,-1.69*open_lid))]
        for i in range(6):
            release=.26+i*.022
            age=max(0,min(1,(t-release)/.36))
            end=ease(.89,1,age)
            size=ease(0,.045,age)*(1-end)
            p=CASE+V((.043*(i%3-1)-age*(1.25+.07*i),-.018*(i%2)-(.18+.08*(i%3))*age,
                      .082+(.70+.08*(i%2))*math.sin(age*math.pi*.84)-.48*age*age))
            if i==0:
                p=CASE+V((.045+.29*math.sin(math.pi*age)-1.65*ease(.43,1,age),-.22*math.sin(math.pi*age),
                          .082+.49*math.sin(math.pi*.91*age)-.24*age*age))
            rot=Quaternion(AZ,.2*i+.6*math.sin(age*6+i)) @ Quaternion(AY,age*(3.15+i*.45)) @ Quaternion(AX,age*(2.4+1.3*(i%3)))
            out.append(part(page.name,p,rot,(size,)*3))
        return out
    # Hold at the saddle until the finger reaches the handle. The gathered flag
    # is placed back in its clip before the right hand goes back to the rein.
    grasp=pulse(.115,.17,.85,.897,t)
    raised=pulse(.14,.35,.69,.86,t)
    cover=pulse(.36,.53,.63,.74,t)
    deploy=pulse(.20,.36,.67,.81,t)
    # Palm offset follows the grip end of the handle.
    pivot=DOCK*(1-grasp)+V((.025,-.005,.006))*grasp
    stowed=Quaternion(AX,-.08) @ Quaternion(AY,-.99)
    raised_rotation=(Quaternion(AZ,.12+.47*cover) @ Quaternion(AY,.10+1.08*cover) @
                     Quaternion(AX,-.22+.10*math.sin(t*37)))
    rot=stowed.slerp(raised_rotation,raised)
    out=[part(pole.name,pivot,rot,grab=grasp)]
    p=pivot+rot@V((0,0,.495))
    for i,strip in enumerate(strips):
        stretch=.05+.95*deploy
        # Each rigid hem shares its edge pivot with the following panel.
        q=rot @ Quaternion(AZ,(((-1)**i)*1.20*(1-deploy)+(.23*math.sin(t*41-i*.8)+.12)*deploy))
        out.append(part(strip.name,p.copy(),q,(stretch,1,.8+.2*deploy),grasp))
        p+=q@V((-width*stretch,0,0))
    return out


def row_key(p):
    _,loc,q,scale,w=p
    return [round(v,6) for v in [loc.x,-loc.y,loc.z,-q.x,q.y,-q.z,q.w,*scale,w]]


tracks={}
cape_seam_error=0.
for mode in routine_names:
    track=[{"mesh":p[0],"frames":[]} for p in sample_props(mode,0)]
    for f in range(frames+1):
        values=sample_props(mode,f/frames)
        for row,p in zip(track,values):row["frames"].append(row_key(p))
        if mode=="cape":
            for band in range(cape_segment_count-1):
                _,a,qa,sa,_=values[band];_,b,qb,sb,_=values[band+1]
                width_at_join=.185+.048*(band+1)/cape_segment_count
                for side in (-1,0,1):
                    y=width_at_join*side
                    edge_a=a+qa@(V((-1,y,0))*sa)
                    edge_b=b+qb@(V((0,y,0))*sb)
                    cape_seam_error=max(cape_seam_error,(edge_a-edge_b).length)
    tracks[mode]=track
if not review_only:(PROPS/"prop_motion.json").write_text(json.dumps(tracks,separators=(",",":")),encoding="utf8")

# Measure actual world-space hand travel relative to the same reference stride.
from mathutils.kdtree import KDTree
clips={}
for label in actions:
    rider.animation_data.action=actions[label]
    target=LAB/(label+".fbx")
    existing=set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(target),automatic_bone_orientation=False)
    imported=[o for o in bpy.data.objects if o not in existing]
    rig=next(o for o in imported if o.type=="ARMATURE")
    rig_keys=rig.animation_data.action.frame_range[:]
    if abs((rig_keys[1]-rig_keys[0])-frames)>.1:raise ValueError((label,rig_keys))
    meshes=[o for o in imported if o.type=="MESH"]
    if not meshes or not rig.pose.bones.get("hand_R"):raise ValueError(label+" imported without expected rider")
    errors=[];arm_max=0.;base_ends=[]
    original=[o for o in rider.children if o.type=="MESH" and o.name.startswith("m_tunic_short")][0]
    copy=[o for o in meshes if o.name.startswith("m_tunic_short")][0]
    for f in (0,14,28,42,56,70,84):
        scene.frame_set(f)
        ref=bases[(2*f)%28]
        dist=(rider.pose.bones["hand_R"].matrix.translation-ref["hand_R"].translation).length
        if f in (0,84):base_ends.append(dist)
        arm_max=max(arm_max,dist)
        dg=bpy.context.evaluated_depsgraph_get()
        eo=original.evaluated_get(dg)
        verts=[eo.matrix_world@v.co for v in eo.data.vertices]
        # Blender FBX import shifts the clip by one frame.
        scene.frame_set(f+int(rig_keys[0]))
        ec=copy.evaluated_get(bpy.context.evaluated_depsgraph_get())
        tree=KDTree(len(ec.data.vertices))
        for i,v in enumerate(ec.data.vertices):tree.insert(ec.matrix_world@v.co,i)
        tree.balance()
        errors.append(max(tree.find(v)[2] for v in verts))
    clips[label]={"duration_s":3.5,"fbx_bytes":target.stat().st_size,"bones":len(rig.pose.bones),
        "import_key_range":list(rig_keys),"surface_7pose_nearest_mm":round(max(errors)*1000,4),
        "max_right_hand_deviation_m_in_7poses":round(arm_max,4),"endpoint_right_hand_error_m":base_ends}
    if arm_max<.25 or max(base_ends)>.003 or max(errors)>.03:raise ValueError((label,clips[label]))
    for obj in imported:bpy.data.objects.remove(obj,do_unlink=True)

objects={}
for mode in tracks:
    objects[mode]=[]
    for index,row in enumerate(tracks[mode]):
        name=row["mesh"]
        o=bpy.data.objects.new(mode+str(index),meshdata[name]);scene.collection.objects.link(o)
        objects[mode].append(o)

def set_sample(mode,frame):
    active=actions[routine_names[mode]]
    rider.animation_data.action=active
    scene.frame_set(frame)
    hip=rider.pose.bones["neck" if mode=="cape" else "hip"].matrix.translation.copy()
    hand=rider.pose.bones["hand_R"].matrix.translation.copy()
    # The underlying gallop loops independently through all six strides.
    horse.animation_data.action=horse_action
    for c in horse_action.fcurves:
        if not any(mod.type=="CYCLES" for mod in c.modifiers):c.modifiers.new("CYCLES")
    scene.frame_set(frame)
    for group,parts in objects.items():
        for obj,value in zip(parts,sample_props(group,frame/frames)):
            mesh,offset,q,scale,weight=value
            obj.hide_render=(group!=mode or scale.length<.001)
            obj.hide_viewport=obj.hide_render
            if group==mode:
                obj.location=hip.lerp(hand,weight)+offset
                obj.rotation_mode="QUATERNION";obj.rotation_quaternion=q;obj.scale=scale

# Daylight rig and the skinned original mesh. This is a diagnostic source render.
scene.render.engine="CYCLES";scene.cycles.samples=8
scene.cycles.use_denoising=True
scene.render.resolution_x=704;scene.render.resolution_y=496;scene.render.resolution_percentage=100
scene.render.image_settings.file_format="PNG"
world=bpy.data.worlds.new("Daylight")
world.use_nodes=True;scene.world=world
nodes=world.node_tree.nodes
env=nodes.new("ShaderNodeTexEnvironment")
env.image=bpy.data.images.load(str(ROOT/"ArtSource/Daylight/KloppenheimDay.hdr"))
world.node_tree.links.new(env.outputs["Color"],nodes.get("Background").inputs["Color"])
nodes.get("Background").inputs["Strength"].default_value=.62
cam=bpy.data.objects.new("GagSideCamera",bpy.data.cameras.new("GagSideCamera"))
scene.collection.objects.link(cam);scene.camera=cam
cam.data.type="ORTHO";cam.data.ortho_scale=3.35
look=V((-.08,0,1.56));cam.location=(1,-5.35,2.48)
cam.rotation_euler=(look-cam.location).to_track_quat("-Z","Y").to_euler()
bpy.ops.mesh.primitive_plane_add(size=200,location=(0,0,-.04))
ground=bpy.context.object;ground.name="TrackSample"
soil=bpy.data.materials.new("Derby track sample");soil.use_nodes=True
bs=soil.node_tree.nodes.get("Principled BSDF")
bs.inputs["Roughness"].default_value=.93
tc=soil.node_tree.nodes.new("ShaderNodeTexCoord")
mapping=soil.node_tree.nodes.new("ShaderNodeMapping");mapping.inputs["Scale"].default_value=(90,90,90)
soil.node_tree.links.new(tc.outputs["UV"],mapping.inputs["Vector"])
tex=soil.node_tree.nodes.new("ShaderNodeTexImage")
tex.image=bpy.data.images.load(str(ROOT/"ArtSource/Ground/raked_dirt_diff_2k.jpg"))
soil.node_tree.links.new(mapping.outputs["Vector"],tex.inputs["Vector"]);soil.node_tree.links.new(tex.outputs["Color"],bs.inputs["Base Color"])
ground.data.materials.append(soil)
sun=bpy.data.lights.new("Soft Sun","SUN");sun.energy=2;sun.angle=math.radians(4)
light=bpy.data.objects.new("Soft Sun",sun);scene.collection.objects.link(light)
light.rotation_euler=V((-.72,.58,-1.12)).to_track_quat("-Z","Y").to_euler()
def switchable_texture(material_name,first,second):
    mat=bpy.data.materials[material_name]
    bs=mat.node_tree.nodes.get("Principled BSDF")
    mix=mat.node_tree.nodes.new("ShaderNodeMixRGB")
    for socket,path in zip((1,2),(first,second)):
        tex=mat.node_tree.nodes.new("ShaderNodeTexImage")
        tex.image=bpy.data.images.load(str(LAB/"Textures"/path),check_existing=True)
        mat.node_tree.links.new(tex.outputs["Color"],mix.inputs[socket])
    mat.node_tree.links.new(mix.outputs[0],bs.inputs["Base Color"])
    return mix.inputs[0]


coat_switch=switchable_texture("horse_brown","horse_black.png","horse_white.png")
coatmat=bpy.data.materials["horse_brown"].node_tree
coatpin=coatmat.nodes.get("Principled BSDF").inputs["Base Color"]
first_two_coats=coatpin.links[0].from_socket
cape_coat=coatmat.nodes.new("ShaderNodeTexImage")
cape_coat.image=bpy.data.images.load(str(LAB/"Textures/horse_gray.png"),check_existing=True)
coat3=coatmat.nodes.new("ShaderNodeMixRGB")
coatmat.links.new(first_two_coats,coat3.inputs[1]);coatmat.links.new(cape_coat.outputs["Color"],coat3.inputs[2])
coatmat.links.new(coat3.outputs[0],coatpin)
silks=bpy.data.materials["Silks"].node_tree
bs=silks.nodes.get("Principled BSDF")
cloth_in=bs.inputs["Base Color"].links[0].from_socket
dye=silks.nodes.new("ShaderNodeMixRGB")
dye.inputs[1].default_value=(.068,.087,.11,1)
dye.inputs[2].default_value=(.52,.056,.065,1)
lum=silks.nodes.new("ShaderNodeRGBToBW");silks.links.new(cloth_in,lum.inputs[0])
density=silks.nodes.new("ShaderNodeMath");density.operation="MULTIPLY"
density.inputs[1].default_value=4.2;silks.links.new(lum.outputs[0],density.inputs[0])
dye3=silks.nodes.new("ShaderNodeMixRGB");silks.links.new(dye.outputs[0],dye3.inputs[1])
dye3.inputs[2].default_value=(.034,.22,.235,1)
tinted=silks.nodes.new("ShaderNodeMixRGB");tinted.blend_type="MULTIPLY";tinted.inputs[0].default_value=1
silks.links.new(dye3.outputs[0],tinted.inputs[1]);silks.links.new(density.outputs[0],tinted.inputs[2])
silks.links.new(tinted.outputs[0],bs.inputs["Base Color"])
for mode,frame in (("papers",39),("flag",44),("cape",37)):
    coat_switch.default_value=dye.inputs[0].default_value=int(mode=="flag")
    coat3.inputs[0].default_value=dye3.inputs[0].default_value=int(mode=="cape")
    cam.data.ortho_scale=3.76 if mode=="flag" else 3.35
    set_sample(mode,frame)
    scene.render.filepath=str(REVIEW/(mode+".png"))
    bpy.ops.render.render(write_still=True)
from mathutils.geometry import intersect_ray_tri
samples=[]
sight_frames=[]
left_errors=[]
left_grip_errors=[]
sequence=list(routine_names)
for i in range(len(sequence)*frames+1):
    segment=min(i//frames,len(sequence)-1)
    mode=sequence[segment]
    local=i-segment*frames
    set_sample(mode,local)
    hand_ref=bases[(2*local)%28]["hand_L"].translation.copy()
    left_errors.append((rider.pose.bones["hand_L"].matrix.translation-hand_ref).length)
    left_grip_errors.append((rider.pose.bones["hand_L"].matrix.translation-rider.pose.bones["ReinGrip_L"].matrix.translation).length)
    samples.append([(obj,obj.location.copy(),obj.rotation_quaternion.copy(),obj.scale.copy(),obj.hide_render)
                    for parts in objects.values() for obj in parts])
    if mode=="flag":
        eye=rider.pose.bones["CameraEye"].matrix.translation.copy()
        key_parts=sample_props("flag",local/frames)
        hand=rider.pose.bones["hand_R"].matrix.translation
        hip=rider.pose.bones["hip"].matrix.translation
        on_sight=False
        for _,pos,q,scale,w in key_parts[1:]:
            edge=hip.lerp(hand,w)+pos
            points=[edge+q@(V(p)*scale) for p in [(0,0,0),(-width,0,0),(-width,0,-.28),(0,0,-.28)]]
            for ids in ((0,1,2),(0,2,3)):
                hit=intersect_ray_tri(*[points[j] for j in ids],AX,eye,True)
                if hit and (hit-eye).dot(AX)>0:on_sight=True
        if on_sight:sight_frames.append(local)

combined=bpy.data.actions.new("Racecourse prop review")
for curve in actions["RiderPapers"].fcurves:
    c=combined.fcurves.new(curve.data_path,index=curve.array_index,action_group=curve.group.name)
    values=[]
    for segment,mode in enumerate(sequence):
        source=actions[routine_names[mode]].fcurves.find(curve.data_path,index=curve.array_index)
        values.extend((segment*frames+k.co.x,k.co.y) for k in source.keyframe_points
                      if k.co.x<frames or segment==len(sequence)-1)
    c.keyframe_points.add(len(values))
    c.keyframe_points.foreach_set("co",[v for pair in values for v in pair])
    for k in c.keyframe_points:k.interpolation="LINEAR"
    c.update()
rider.animation_data.action=combined
for i,records in enumerate(samples):
    for obj,loc,q,s,hidden in records:
        obj.location=loc;obj.rotation_quaternion=q;obj.scale=s
        obj.hide_render=hidden;obj.hide_viewport=hidden
        for field in ("location","rotation_quaternion","scale","hide_render","hide_viewport"):
            obj.keyframe_insert(field,frame=i)
for parts in objects.values():
    for obj in parts:
        for curve in obj.animation_data.action.fcurves:
            for k in curve.keyframe_points:k.interpolation="LINEAR"
for socket,active_mode in ((coat_switch,"flag"),(dye.inputs[0],"flag"),(coat3.inputs[0],"cape"),(dye3.inputs[0],"cape")):
    for segment,mode in enumerate(sequence):
        a=segment*frames
        socket.default_value=int(mode==active_mode)
        socket.keyframe_insert("default_value",frame=a)
        socket.keyframe_insert("default_value",frame=a+frames-1)
scene.frame_start=0;scene.frame_end=frames*len(sequence)
cam.data.ortho_scale=3.76
scene.timeline_markers.new("Dispatch case",frame=0);scene.timeline_markers.new("Supporter's flag",frame=84)
scene.timeline_markers.new("Cape catches wind",frame=168)
scene.frame_set(39)
for scr in bpy.data.screens:
    for area in scr.areas:
        if area.type=="VIEW_3D":
            area.spaces.active.region_3d.view_perspective="CAMERA"
bpy.ops.wm.save_as_mainfile(filepath=str(PROPS/"PropReview.blend"),compress=True,relative_remap=True)
report={"renderer":"Blender 3.3.21 Cycles offline","samples":8,"clips":clips,
    "pieces":{k:len(v) for k,v in tracks.items()},"flag_panels":segments,
    "flag_intersects_horizontal_eye_ray_in_frames":sight_frames,
    "max_left_hand_displacement_from_reference_rein_mm":round(1000*max(left_errors),2),
    "actual_max_left_hand_to_rein_marker_mm":round(1000*max(left_grip_errors),4),
    "max_cape_segment_edge_gap_mm":round(1000*cape_seam_error,4),
    "timeline_samples_per_track":frames+1,"max_bone_endpoint_authored_error_m":rest_errors}
(REVIEW/"checks.json").write_text(json.dumps(report,indent=2),encoding="utf8")
print("PROP_ACTIONS_CHECK",json.dumps(report),flush=True)


