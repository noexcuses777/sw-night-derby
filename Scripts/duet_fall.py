"""Paired stunt poses for the two helmeted operators. Mesh axes are X forward, Y left, Z up."""
import math
from mathutils import Matrix, Vector


def sample(keys, t):
    """Shape-preserving cubic between director's marks, with zero speed at a held mark."""
    times = [k[0] for k in keys]
    def slope(i, j):
        return (keys[i+1][j]-keys[i][j])/(times[i+1]-times[i])
    def tangent(i, j):
        if i == 0 or i+1 == len(keys):
            return 0.
        p, q = slope(i-1,j), slope(i,j)
        return 2*p*q/(p+q) if p*q > 0. else 0.
    end = next((i for i in range(1,len(keys)) if times[i] >= t),len(keys)-1)
    k = end-1
    dt = times[end]-times[k]
    u = max(0.,min(1.,(t-times[k])/dt))
    h = u*u*(3.-2.*u)
    return tuple((1.-h)*keys[k][j]+h*keys[end][j]+dt*(u*(1.-u)**2*tangent(k,j)
                 +u*u*(u-1.)*tangent(end,j)) for j in range(1,len(keys[0])))


# Coordinates below are relative to the landing patch. The launch supplies a
# second, ballistic transform to the entire skeleton after joint targets solve.
# time, hip fore/aft, outboard, height, body pitch, side lean, head yaw
BODY = (
    (0.,-.015,0.,.90,10.,0.,0.), (.11,.015,.01,.87,15.,3.,-4.),
    (.152,.035,.035,.84,25.,8.,-8.), (.203,.065,.070,.83,43.,15.,-12.),
    (.260,.115,.105,.77,60.,22.,-15.), (.321,.145,.141,.67,76.,29.,-11.),
    (.375,.145,.160,.55,82.,31.,-5.), (.409,.110,.166,.45,86.,30.,4.),
    (.439,.040,.171,.298,86.,28.,5.), (.469,.015,.173,.279,85.,26.,7.),
    (.50,.025,.168,.31,81.,22.,14.), (.54,.062,.152,.315,75.,17.,23.),
    (.60,.130,.113,.397,54.,12.,18.), (.66,.169,.071,.467,47.,8.,7.),
    (.715,.173,.045,.565,37.,4.,-3.), (.78,.120,.028,.704,29.,1.,-13.),
    (.83,.053,.010,.813,22.,0.,-16.), (.873,.015,0.,.89,13.,0.,-10.),
    (.912,-.003,0.,.865,18.,0.,-5.), (.955,-.010,0.,.89,13.,0.,-2.),
    (1.,-.015,0.,.90,10.,0.,0.))

# Outside boot trails in the dive. On impact its knee and toe form the
# back of a half-kneel. The other heel stays on one patch while the hips
# move over that foot. Each returning boot lifts before it travels.
# time, outside toe x/y, pitch, sole lift, inside toe x/y, pitch, sole lift
FEET = (
    (0.,.17,.12,0.,0.,-.15,.12,0.,0.), (.098,.22,.13,4.,.045,.03,.13,0.,0.),
    (.155,.10,.16,24.,0.,.26,.15,-4.,.06),
    (.216,-.19,.21,46.,.12,.28,.20,-9.,.11),
    (.277,-.43,.24,61.,.29,.18,.22,7.,.10),
    (.33,-.62,.253,69.,.33,.06,.24,15.,.07),
    (.38,-.702,.245,68.,.19,.27,.205,2.,.05),
    (.415,-.737,.23,64.,.03,.355,.17,0.,0.),
    (.45,-.737,.23,64.,0.,.355,.17,0.,0.),
    (.62,-.737,.23,64.,0.,.355,.17,0.,0.),
    (.659,-.695,.23,60.,.055,.355,.17,0.,0.),
    (.721,-.360,.18,37.,.14,.355,.17,0.,0.),
    (.777,-.094,.14,9.,.055,.355,.17,0.,0.),
    (.81,-.065,.13,0.,0.,.355,.17,0.,0.),
    (.858,-.065,.13,0.,0.,.355,.17,0.,0.),
    (.89,-.065,.13,0.,0.,.325,.16,4.,.065),
    (.925,-.065,.13,0.,0.,.202,.133,3.,.083),
    (.964,-.065,.13,0.,0.,.115,.13,0.,0.),
    (1.,-.065,.13,0.,0.,.115,.13,0.,0.))

# The near hand meets the turf at the end of the flight; the free arm
# sweeps round for balance and reaches for the hatch once the boot is loaded.
PALMS = (
    (0.,.035,.286,1.13,.035,.286,1.13), (.115,.035,.29,1.10,.035,.29,1.10),
    (.168,.14,.34,1.01,-.05,.35,1.14), (.230,.39,.403,.86,-.14,.42,1.13),
    (.297,.57,.424,.66,-.12,.50,.99), (.35,.625,.438,.44,-.05,.49,.86),
    (.387,.578,.412,.245,.08,.428,.71), (.417,.47,.397,.04,.21,.366,.62),
    (.440,.428,.392,.00,.29,.31,.56), (.52,.428,.392,.00,.27,.24,.55),
    (.550,.428,.392,.00,.245,.21,.56), (.58,.427,.38,.055,.238,.214,.57), (.63,.423,.335,.235,.22,.22,.60),
    (.715,.315,.300,.51,.17,.29,.70), (.79,.145,.305,.82,.08,.31,.89),
    (.873,.035,.286,1.13,.035,.286,1.13), (1.,.035,.286,1.13,.035,.286,1.13))


def race_seconds(t, rear):
    alpha = .047+.953*t if rear else t
    return 4.95*alpha*(.15+.85*alpha)


def launch(t, rear):
    # The race director warps the first second of the cue. Evaluate the free
    # flight in seconds, so peak height and descent follow one gravity arc.
    toe_off, landing = (.153,.406) if rear else (.160,.415)
    elapsed = race_seconds(t,rear)-race_seconds(toe_off,rear)
    duration = race_seconds(landing,rear)-race_seconds(toe_off,rear)
    if not 0. < elapsed < duration:
        return 0.
    return .5*9.81*elapsed*(duration-elapsed)


def sole_vertex_offsets(mesh, rests):
    """Actual heel, toe and glove vertices relative to their joints in rest pose."""
    clouds = {}
    for part in ('hand_L','hand_R','foot_L','foot_R'):
        side=part[-1]
        ids={v.index for v in mesh.vertex_groups if v.name==part or
             (v.name.endswith('_'+side) and
              v.name.startswith(('finger','thumb') if part.startswith('hand') else ('toe',)))}
        cloud = [v.co-rests[part].translation for v in mesh.data.vertices
                 if sum(w.weight for w in v.groups if w.group in ids) > .55]
        if not cloud:
            raise ValueError('Could not find stance vertices for ' + part)
        clouds[part] = cloud
    return clouds


def make_fall(p, rests, clouds, translate, t, rear):
    hand = -1 if rear else 1
    x,y,z,pitch,lean,turn = sample(BODY,t)
    degrees = math.radians
    # Put the fall beside the joint and through the open end of the shell.
    # Front and rear operators shift their weight to opposite sides.
    if rear:
        x *= .78
        pitch *= .97
        turn *= -.72
        # The trailing carrier recoils farther at the ribs before pitching
        # over. Both legs are airborne, with the near heel higher behind him.
        pitch+=9.*math.exp(-((t-.285)/.071)**2)
    translate(p,Vector((x,hand*y,z))-p.loc('hip'))
    p.turn('hip',degrees(-hand*lean*.62),'X')
    # Rotate about the hips during flight, allowing the chest to lead. On
    # landing, distribute flexion along the spine as the shoulder yields.
    airborne = math.exp(-((t-.29)/.107)**4)
    p.turn('hip',degrees(pitch*(.29+.42*airborne)),'Y')
    p.turn('spine',degrees(pitch*(.36-.20*airborne)),'Y')
    p.turn('spine1',degrees(pitch*(.22-.14*airborne)),'Y')
    p.turn('chest',degrees(pitch*(.13-.08*airborne)),'Y')
    p.turn('chest',degrees(-hand*lean*.38),'X')
    # The leading shoulder goes down; the other winds back to counter the fall.
    spin=max(0.,1.-abs(t-.218)/.089)
    p.turn('chest',degrees(hand*(24. if rear else 16.)*spin**2),'Z')
    p.turn('neck',degrees(-pitch*(.43-.19*airborne)),'Y')
    p.turn('head',degrees(hand*turn),'Z')
    foot = sample(FEET,t)
    palms = sample(PALMS,t)
    for label, sign in (('L',1),('R',-1)):
        outside = sign == hand
        ix = 0 if outside else 4
        ax,ay,angle,lift = foot[ix:ix+4]
        if rear and outside:
            # The rear performer overruns the failed joint and kicks one loose 
            # boot up behind the pelvis before it folds under the landing knee.
            kick=max(0.,1.-((t-.292)/.115)**2)**2
            lift+=.19*kick
            ax-=.085*kick
        if rear and not outside:
            # The lead wearer's folded left boot points into the landing
            # gap. Land this shoe one boot-width inside it, then bring it
            # back to the normal rail width during its airborne return step.
            settle=sample(((0.,0.),(.30,0.),(.395,1.),(.861,1.),(.965,0.),(1.,0.)),t)[0]
            ay-=.105*settle
        boot = 'foot_'+label
        rot = Matrix.Rotation(degrees(angle),3,'Y')
        toe = max(clouds[boot],key=lambda v:v.x)
        dz = min((rot @ v).z for v in clouds[boot])
        # Rotating a braced foot about the toe keeps it over the same patch of turf.
        ankle = Vector((ax+toe.x-(rot@toe).x,sign*ay,lift-dz+.003))
        leg=('thigh_'+label,'leg_'+label,boot)
        pole=Vector((1.,sign*.15,0.))
        if outside:
            # A loaded knee pads the leg against the turf. Swivel the knee
            # around its hip–ankle axis so that its front surface cannot sink.
            hip,knee,old_ankle=(p.loc(n) for n in leg)
            line=ankle-hip
            axis=line.normalized()
            upper=(knee-hip).length
            lower=(old_ankle-knee).length
            distance=max(abs(upper-lower)+.0003,min(upper+lower-.0003,line.length))
            along=(upper*upper-lower*lower+distance*distance)/(2.*distance)
            radius=math.sqrt(max(0.,upper*upper-along*along))
            natural=(pole-axis*pole.dot(axis)).normalized()
            center=hip+along*axis
            if center.z+radius*natural.z < .0625 and radius>.001:
                high=Vector((0,0,1))-axis*axis.z
                vertical=high.length
                if vertical>.001:
                    high.normalize()
                    tangent=axis.cross(high)
                    if tangent.dot(natural)<0:tangent.negate()
                    c=max(-1.,min(1.,(.0625-center.z)/(radius*vertical)))
                    pole=high*c+tangent*math.sqrt(max(0.,1.-c*c))
        p.reach(leg,ankle,pole,rests[boot])
        p.turn(boot,degrees(angle),'Y')
        ix = 0 if outside else 3
        hx,hy,hz = palms[ix:ix+3]
        wrist='hand_'+label
        # Rotate the palm into the turf; wrist remains above the actual glove surface.
        plant = max(0.,1.-hz/.55) if outside else 0.
        tilt = degrees(-57.)*plant
        hrot = Matrix.Rotation(tilt,3,'Y')
        gap = -min((hrot@v).z for v in clouds[wrist])
        goal = Vector((hx,hy*sign,hz+gap*plant+.004*plant))
        # Keep the elbow sprung during the dive. A fully extended chain changes
        # flexion too abruptly in the frame where the glove reaches the turf.
        arm=('arm_'+label,'forearm_'+label,wrist)
        shoulder,elbow,hand_joint=(p.loc(n) for n in arm)
        extension = (elbow-shoulder).length+(hand_joint-elbow).length
        spring=max(0.,min(1.,(t-.10)/.05,(.31-t)/.035))
        reach=goal-shoulder
        limit = extension-.012-.066*spring
        if reach.length>limit:
            goal=shoulder+reach.normalized()*limit
        # As the torso folds, the free elbow points down and to the side.
        # Keeping that pole away from the shoulder-to-palm axis prevents a
        # sudden change of elbow plane just before the hand picks up the rail.
        pole = Vector((-.63,sign*.78,-.10)) if outside else Vector((.27,sign*.72,-.63))
        p.reach(arm,goal,pole,rests[wrist])
        p.turn(wrist,tilt,'Y')
    # Hip, head, hands and both boots share the same unpowered flight. The
    # torn shells have independent inertia in DerbyDuet, never dragging a
    # planted glove. The root keeps moving with the on-track trip trajectory.
    translate(p, (0.,0.,launch(t,rear)))
    return p
