"""Build and independently reimport three rider actions. Blender 3.3 LTS.

blender -b --factory-startup --disable-autoexec -t 8 --python-exit-code 3 -P Scripts/build_rider_gags.py
Add '-- --no-renders' for just FBX export and motion measurements.
Generate the labelled contact sheet with Python and Pillow:
python Scripts/build_rider_gags.py --sheet
"""
import json
import math
import sys
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1]
RIG = PROJECT / "ArtSource" / "RigLab"
EVIDENCE = PROJECT / "Docs" / "ArtReview" / "RiderActions"
WITNESS = {'RiderWave':(3,37,49,82),'RiderPedal':(3,33,44,82),'RiderBow':(3,15,34,68)}


def contact_sheet():
    from PIL import Image, ImageDraw, ImageFont
    width, height, gap, heading, label = 350,241,6,45,27
    sheet=Image.new('RGB',(4*(width+gap)+gap,heading+3*(height+label+gap)),(24,34,33))
    draw=ImageDraw.Draw(sheet)
    font=ImageFont.truetype(str(PROJECT/'Content/UI/DerbyKorean.ttf'),17)
    title=ImageFont.truetype(str(PROJECT/'Content/UI/DerbyKorean.ttf'),23)
    draw.text((9,5),'기수 동작 검수    /    Blender FBX 재임포트',font=title,fill=(247,238,217))
    names=('5번 카메라 포즈','6번 페달링','8번 결승 착각')
    for row,(name,frames) in enumerate(WITNESS.items()):
        for col,frame in enumerate(frames):
            left=gap+col*(width+gap)
            top=heading+row*(height+label+gap)
            with Image.open(EVIDENCE/f'{name}-{frame:02d}.png') as image:
                sheet.paste(image.convert('RGB').resize((width,height),Image.Resampling.LANCZOS),(left,top))
            draw.text((left+2,top+height+1),f'{names[row]}   ·   {frame/24:.2f}초',
                      font=font,fill=(236,233,217))
    sheet.save(EVIDENCE/'RiderActions.jpg',quality=93,subsampling=0)


if '--sheet' in sys.argv:
    contact_sheet()
    raise SystemExit(0)

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector
from mathutils.bvhtree import BVHTree

ACTIONS = {"RiderWave": 84, "RiderPedal": 84, "RiderBow": 70}
LOOP = 14
FPS = 24


def sample(frame):
    bpy.context.scene.frame_set(math.floor(frame), subframe=frame % 1)


def ramp(x, lo, hi):
    f = max(0., min(1., (x - lo) / (hi - lo)))
    return f*f*(3.-2.*f)


def pulse(x, a, b, c, d):
    return ramp(x, a, b) * (1.-ramp(x, c, d))


def pivot(rotation, origin):
    return Matrix.Translation(origin) @ rotation @ Matrix.Translation(-origin)


class Pose:
    def __init__(self, matrices, descendants):
        self.mats = {key: value.copy() for key, value in matrices.items()}
        self.descendants = descendants

    def loc(self, bone):
        return self.mats[bone].translation

    def turn(self, bone, angle, axis):
        self.transform(bone, Matrix.Rotation(angle, 4, axis))

    def transform(self, bone, rotation):
        change = pivot(rotation, self.loc(bone))
        for child in self.descendants[bone]:
            self.mats[child] = change @ self.mats[child]

    def aim(self, bone, child, direction):
        old = self.loc(child) - self.loc(bone)
        self.transform(bone, old.rotation_difference(direction).to_matrix().to_4x4())

    def reach(self, chain, target, pole, keep_tip=None):
        first, middle, last = chain
        start = self.loc(first)
        a = (self.loc(middle)-start).length
        b = (self.loc(last)-self.loc(middle)).length
        toward = target-start
        u = toward.normalized()
        distance = max(abs(a-b)+.0003, min(a+b-.0003, toward.length))
        along = (a*a-b*b+distance*distance)/(2.*distance)
        normal = (pole - u*pole.dot(u)).normalized()
        elbow = start + along*u + math.sqrt(max(0., a*a-along*along))*normal
        self.aim(first, middle, elbow-start)
        self.aim(middle, last, start+u*distance-self.loc(middle))
        if keep_tip is not None:
            target_rot = keep_tip.to_quaternion()
            current = self.mats[last].to_quaternion()
            self.transform(last, (target_rot @ current.inverted()).to_matrix().to_4x4())


def alter(name, base, descendants, fraction):
    p = Pose(base, descendants)
    u = fraction
    lhand = base["hand_L"].translation
    rhand = base["hand_R"].translation
    left = ("arm_L","forearm_L","hand_L")
    right = ("arm_R","forearm_R","hand_R")
    if name == "RiderWave":
        look = pulse(u,.05,.27,.72,.91)
        lift = pulse(u,.14,.34,.68,.88)
        if not look and not lift:
            return p
        wave = math.sin(4.5*math.tau*(u-.32)) * pulse(u,.31,.38,.62,.72)
        # The trackside camera sits to the rider's right. Look, present the glove,
        # wave from the elbow, then spot the runner advancing ahead.
        p.turn("spine1", -.18*look, "Y")
        p.turn("chest", -.29*look, "Z")
        p.turn("neck", -.68*look+.18*pulse(u,.66,.72,.79,.88), "Z")
        right_target = p.loc("arm_R")+Vector((.05+.105*wave, -.34-.036*wave, .29))
        p.reach(right, rhand.lerp(right_target,lift), Vector((-.35,-.74,-.15)))
        p.turn("hand_R", .55*lift+.30*wave,"X")
    elif name == "RiderBow":
        rise = pulse(u,.035,.19,.62,.77)
        bow = pulse(u,.23,.45,.61,.82)
        gather = pulse(u,.69,.80,.86,.95)
        hand = pulse(u,.12,.26,.62,.81)
        if not any((rise,bow,gather,hand)):
            return p
        # Rise from the racing crouch, tip the helmet with right hand at the
        # sternum, stay folded for one beat, then drop back into pursuit.
        p.turn("spine",-.30*rise+.52*bow+.17*gather,"Y")
        p.turn("spine1",-.13*rise+.27*bow,"Y")
        p.turn("chest",.19*bow,"Y")
        p.turn("neck",.39*bow-.27*gather,"Y")
        p.turn("neck",-.28*rise*(1.-bow),"Z")
        salute = p.loc("chest")+Vector((.15,-.015,.115))
        p.reach(right,rhand.lerp(salute,hand),Vector((-.10,-.92,-.14)))
    else:
        spin = pulse(u,.13,.28,.71,.90)
        brace = pulse(u,.04,.20,.75,.95)
        if not brace and not spin:
            return p
        theta = 3.9*math.tau*(u-.15)
        p.turn("chest",.14*brace,"Y")
        p.turn("chest",.08*math.sin(theta)*spin,"X")
        p.turn("neck",-.13*brace,"Y")
        for side, sign in (("L",1),("R",-1)):
            foot, knee, hip = "foot_"+side, "leg_"+side, "thigh_"+side
            phase = theta if sign==1 else theta+math.pi
            dst = base[foot].translation+Vector((.160*math.cos(phase)*spin,
                sign*(.175*brace+.012*spin*math.sin(phase)), (.06+.16*math.sin(phase))*spin))
            p.reach((hip,knee,foot),dst,Vector((.86,.70*sign,.16)),base[foot])
            p.turn(foot,.20*math.cos(phase)*spin,"Y")
        p.reach(right,rhand,Vector((-.6,-.8,-.2)),base["hand_R"])
    # ReinGrip bones are siblings of the hands, so a released rein stays on
    # the horse. The supporting left hand keeps contact through the torso turn.
    p.reach(left,lhand,Vector((-.6,.8,-.2)),base["hand_L"])
    # When the upright bow reaches the end of the arm's range, draw in the
    # flexible left rein with the glove instead of stretching the upper arm.
    p.mats["ReinGrip_L"].translation += p.loc("hand_L")-lhand
    return p


def make_actions():
    bpy.ops.wm.open_mainfile(filepath=str(RIG/"RigLab.blend"))
    rig = bpy.data.objects["RiderRig"]
    ride = bpy.data.actions["RiderGallop"]
    rig.animation_data.action = ride
    bones = list(rig.pose.bones)
    descendants = {b.name:[b.name]+[c.name for c in b.children_recursive] for b in bones}
    rests = {b.name:b.bone.matrix_local.copy() for b in bones}
    reference = []
    for k in range(2*LOOP):
        sample(k/2)
        reference.append({b.name:b.matrix.copy() for b in bones})
    for name, frames in ACTIONS.items():
        action = bpy.data.actions.new(name)
        rig.animation_data.action = action
        curves = {}
        previous = {}
        for i in range(2*frames+1):
            t = i/2.
            pose = alter(name,reference[i % (2*LOOP)],descendants,t/frames)
            for b in bones:
                m = pose.mats[b.name]
                local = rests[b.name].inverted_safe()
                if b.parent:
                    parent = b.parent.name
                    local = local @ rests[parent] @ pose.mats[parent].inverted_safe()
                loc, rot, scale = (local @ m).decompose()
                if b.name in previous:
                    rot.make_compatible(previous[b.name])
                previous[b.name] = rot.copy()
                for prop, values in (("location",loc),("rotation_quaternion",rot),("scale",scale)):
                    for index,value in enumerate(values):
                        curves.setdefault((b.name,prop,index), []).extend((t,value))
        for (bone,prop,index),keys in curves.items():
            curve = action.fcurves.new(f'pose.bones["{bone}"].{prop}',index=index,action_group=bone)
            curve.keyframe_points.add(len(keys)//2)
            curve.keyframe_points.foreach_set('co',keys)
            for key in curve.keyframe_points:
                key.interpolation = 'LINEAR'
            curve.update()
        bpy.ops.object.select_all(action='DESELECT')
        rig.select_set(True)
        for child in rig.children:
            if child.type=='MESH':
                child.select_set(True)
        bpy.context.view_layer.objects.active = rig
        scene = bpy.context.scene
        scene.frame_start = 0
        scene.frame_end = frames
        sample(0)
        bpy.ops.export_scene.fbx(filepath=str(RIG/(name+".fbx")), use_selection=True,
            axis_forward='-Y',axis_up='Z',apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',
            add_leaf_bones=False,bake_anim=True,bake_anim_use_all_actions=False,
            bake_anim_use_nla_strips=False,bake_anim_step=.5,bake_anim_simplify_factor=0,path_mode='RELATIVE')


def import_fbx(name, action_only=False):
    before = set(bpy.data.objects)
    clips = set(bpy.data.actions)
    bpy.ops.import_scene.fbx(filepath=str(RIG/(name+".fbx")),use_image_search=True,anim_offset=1)
    objects = set(bpy.data.objects)-before
    if not action_only:
        return next(x for x in objects if x.type=='ARMATURE')
    clip, = set(bpy.data.actions)-clips
    clip.use_fake_user=True
    for obj in objects:
        bpy.data.objects.remove(obj,do_unlink=True)
    return clip


def world_loc(arm, bone):
    return arm.matrix_world @ arm.pose.bones[bone].head


def set_stage():
    scene = bpy.context.scene
    scene.render.engine='CYCLES'
    scene.cycles.samples=6
    scene.cycles.use_denoising=True
    scene.world=bpy.data.worlds.new("Test daylight")
    scene.world.use_nodes=True
    nodes=scene.world.node_tree.nodes
    environment=nodes.new("ShaderNodeTexEnvironment")
    environment.image=bpy.data.images.load(str(PROJECT/"ArtSource/Daylight/KloppenheimDay.hdr"))
    scene.world.node_tree.links.new(environment.outputs['Color'],nodes['Background'].inputs['Color'])
    nodes['Background'].inputs['Strength'].default_value=.63
    bpy.ops.object.light_add(type='SUN',location=(1,-3,4))
    light=bpy.context.object
    light.rotation_euler=(.48,-.35,-.7)
    light.data.energy=2.6
    light.data.angle=.08
    bpy.ops.mesh.primitive_plane_add(size=300,location=(0,0,-.037))
    floor=bpy.context.object
    mat=bpy.data.materials.new('Training sand')
    mat.diffuse_color=(.22,.15,.08,1)
    floor.data.materials.append(mat)
    bpy.ops.object.camera_add(location=(1.55,-5.2,2.32))
    camera=bpy.context.object
    camera.rotation_euler=(Vector((.14,0,1.29))-camera.location).to_track_quat('-Z','Y').to_euler()
    camera.data.lens=43
    scene.camera=camera
    scene.render.resolution_x=640
    scene.render.resolution_y=440
    scene.render.resolution_percentage=100
    scene.render.image_settings.file_format='PNG'


def dress_for_review(name, horse, rider):
    style={
        'RiderWave':('horse_skewbald.png',(.30,.07,.20,1)),
        'RiderPedal':('horse_bay_02.png',(.54,.19,.045,1)),
        'RiderBow':('horse_dark_chestnut.png',(.16,.12,.31,1))
    }[name]
    materials={slot.material for parent in (horse,rider) for part in parent.children
               if part.type=='MESH' for slot in part.material_slots if slot.material}
    for mat in materials:
        tag=mat.name.split('.')[0]
        if tag not in ('Silks','horse_brown') or not mat.use_nodes:
            continue
        nodes=mat.node_tree.nodes
        if tag=='horse_brown':
            base=next((n for n in nodes if n.type=='TEX_IMAGE' and n.image and 'horse_' in n.image.name and 'norm' not in n.image.name),None)
            if base:
                base.image=bpy.data.images.load(str(RIG/'Textures'/style[0]),check_existing=True)
        else:
            shader=next(n for n in nodes if n.type=='BSDF_PRINCIPLED')
            color=shader.inputs['Base Color']
            mix=nodes.get('EntrantSilks')
            if mix is None:
                mix=nodes.new('ShaderNodeMixRGB')
                mix.name='EntrantSilks'
                mix.blend_type='MULTIPLY'
                mix.inputs['Fac'].default_value=.8
                if color.links:
                    source=color.links[0].from_socket
                    mat.node_tree.links.new(source,mix.inputs[1])
                mat.node_tree.links.new(mix.outputs[0],color)
            mix.inputs[2].default_value=style[1]


def audit():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    EVIDENCE.mkdir(parents=True,exist_ok=True)
    scene=bpy.context.scene
    scene.render.fps=FPS
    horse=import_fbx("Horse")
    rider=import_fbx("Rider")
    gait=import_fbx("HorseGallop",True)
    rider_base=import_fbx("RiderGallop",True)
    clips={name:import_fbx(name,True) for name in ACTIONS}
    track=horse.animation_data_create().nla_tracks.new()
    strip=track.strips.new("HorseGallop",1,gait)
    strip.repeat=10
    rider.animation_data_create().action=rider_base
    tracked=['hip','neck','head','arm_R','hand_R','hand_L','foot_L','foot_R','ReinGrip_L','ReinGrip_R']
    base=[]
    for i in range(2*LOOP):
        sample(1+i/2)
        base.append({b:world_loc(rider,b).copy() for b in tracked})
    body=bpy.data.objects["Tessalian_horse"]
    stirrups=[bpy.data.objects["Stirrup_"+s] for s in ["L","R"]]
    tunic=bpy.data.objects["m_tunic_short"]
    boots=sorted({v for face in tunic.data.polygons
                  if tunic.material_slots[face.material_index].material.name.startswith('BootLeather')
                  for v in face.vertices})
    include_render='--no-renders' not in sys.argv
    requested = next((a.partition('=')[2] for a in sys.argv if a.startswith('--render-action=')), None)
    if requested and requested not in ACTIONS:
        raise ValueError('Unknown rider action '+requested)
    if include_render:
        set_stage()
    data={}
    for name,frames in ACTIONS.items():
        clip=clips[name]
        rider.animation_data.action=clip
        if abs(clip.frame_range[1]-clip.frame_range[0]-frames)>.01:
            raise ValueError((name,'clip length',clip.frame_range[:]))
        hand_gaps=[]
        left_gaps=[]
        tip_errors=[]
        ankle_separation=[]
        foot_offsets=[]
        target_lean=[]
        arm_shift=[]
        surface=[]
        boot_surface=[]
        for i in range(2*frames+1):
            sample(1+i/2)
            p={b:world_loc(rider,b) for b in tracked}
            q=base[i%(2*LOOP)]
            hand_gaps.append((p['hand_R']-p['ReinGrip_R']).length)
            left_gaps.append((p['hand_L']-p['ReinGrip_L']).length)
            foot_offsets.append([list(p['foot_'+side]-q['foot_'+side]) for side in ('L','R')])
            ankle_separation.append(p['foot_L'].y-p['foot_R'].y)
            arm_shift.append((p['hand_R']-q['hand_R']).length)
            inclination=lambda point:math.degrees(math.atan2(point.x, point.z))
            target_lean.append(inclination(p['neck']-p['hip'])-inclination(q['neck']-q['hip']))
            if i in (0,2*frames):
                tip_errors.append(max((p[b]-q[b]).length for b in tracked))
            if name=="RiderPedal" and .28 < i/(2*frames) < .71 and i%2==0:
                deps=bpy.context.evaluated_depsgraph_get()
                skin=body.evaluated_get(deps)
                tree=BVHTree.FromPolygons([skin.matrix_world @ v.co for v in skin.data.vertices],
                    [list(f.vertices) for f in skin.data.polygons],all_triangles=False)
                for piece in stirrups:
                    mesh=piece.evaluated_get(deps)
                    for v in mesh.data.vertices:
                        point=mesh.matrix_world @ v.co
                        near,normal,_,dist=tree.find_nearest(point)
                        surface.append(dist if (point-near).dot(normal)>=0 else -dist)
                outfit=tunic.evaluated_get(deps)
                for k in boots:
                    point=outfit.matrix_world @ outfit.data.vertices[k].co
                    near,normal,_,dist=tree.find_nearest(point)
                    boot_surface.append(dist if (point-near).dot(normal)>=0 else -dist)
        feet=np.asarray(foot_offsets)
        summary={'duration_s':frames/FPS,'frames':frames,'reimport_range':list(clip.frame_range),
            'sample_rate_hz':48,'endpoints_max_bone_origin_error_m':max(tip_errors),
            'right_hand_max_distance_from_rein_m':max(hand_gaps),'left_hand_max_distance_from_rein_m':max(left_gaps),
            'right_hand_max_travel_from_riding_pose_m':max(arm_shift),
            'torso_change_degrees':[min(target_lean),max(target_lean)],
            'ankle_min_lateral_separation_m':min(ankle_separation),
            'left_ankle_xz_excursion_m':[float(np.ptp(feet[:,0,k])) for k in (0,2)]}
        if surface:
            summary['stirrup_vertex_to_horse_signed_min_m']=min(surface)
            summary['stirrup_samples_inside_horse']=sum(float(v)<0 for v in surface)
            summary['stirrup_samples']=len(surface)
            summary['boot_vertex_to_horse_signed_min_m']=min(boot_surface)
            summary['boot_samples_inside_horse']=sum(float(v)<0 for v in boot_surface)
            summary['boot_samples']=len(boot_surface)
            active=feet[int(.29*len(feet)):int(.70*len(feet))]
            summary['opposite_ankle_x_correlation']=float(np.corrcoef(active[:,0,0],active[:,1,0])[0,1])
        if max(tip_errors)>.006:
            raise RuntimeError((name,'end pose diverged from gallop',max(tip_errors)))
        data[name]=summary
        if include_render and (not requested or name==requested):
            dress_for_review(name,horse,rider)
            for frame in WITNESS[name]:
                sample(1+frame)
                scene.render.filepath=str(EVIDENCE/f"{name}-{frame:02d}.png")
                bpy.ops.render.render(write_still=True)
    (EVIDENCE/'measured.json').write_text(json.dumps(data,indent=2),encoding='utf8')
    print('RIDER_GAG_AUDIT',json.dumps(data),flush=True)


if __name__=='__main__':
    if '--audit-only' not in sys.argv:
        make_actions()
    audit()
