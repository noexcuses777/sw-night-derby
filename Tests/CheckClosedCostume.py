"""Sample every vertex of the airborne and resting split shells against both oval rails."""
from pathlib import Path
import json
import math
import struct
import sys

import numpy as np

project = Path(__file__).resolve().parents[1]
art = project / "ArtSource/DuetHorse"
data = memoryview(Path(sys.argv[1]).read_bytes())
assert data[:8].tobytes() == b"ODDRUN01"
offset = 20

def read(fmt):
    global offset
    values = struct.unpack_from("<" + fmt, data, offset)
    offset += struct.calcsize("<" + fmt)
    return values

def skip_string():
    global offset
    size, = read("I")
    offset += size

def rotation(pitch, yaw, roll):
    sp, sy, sr = np.sin(np.radians([pitch, yaw, roll]))
    cp, cy, cr = np.cos(np.radians([pitch, yaw, roll]))
    return np.array([[cp*cy,sr*sp*cy-cr*sy,-cr*sp*cy-sr*sy],
                     [cp*sy,sr*sp*sy+cr*cy,cy*sr-cr*sp*sy],
                     [sp,-sr*cp,cr*cp]])

def ease(a,b,t):
    u=max(0.,min(1.,(t-a)/(b-a)))
    return u*u*(3.-2.*u)

def window(a,b,c,d,t):
    return ease(a,b,t)*(1.-ease(c,d,t))

skip_string()
rules, clock, count, rows, cue_count = read("IdIII")
assert rules >= 7
types=[]
for _ in range(count):
    types.extend(read("i"))
    skip_string()
    read("d")
slot=types.index(7)
cues=[read("iidd") for _ in range(cue_count)]
start,duration=next((start,duration) for who,kind,start,duration in cues if who==slot and kind==1)
keys=np.frombuffer(data[offset:],dtype="<i4").reshape(rows,count,3)
stride=json.loads((project/"Content/Data/rigs.json").read_text("utf-8-sig"))["entrants"][7]["strideMeters"]
half_straight=(1200.-160.*math.pi)/4.
rail=10.
floor=10.
left,right=0.,0.
for rear,role in enumerate(("Front","Rear")):
    def cloud(name):
        faces=json.loads((art/f"Duet{name}.json").read_text())["faces"]
        return np.array(sorted({tuple(p[:3]) for face in faces for p in face[1:]}))
    vertices=cloud(role)
    pilot=np.vstack([cloud("Pilot"),cloud("PilotHead")]) if rear else None
    for clock_fraction in np.linspace(0.,1.,round(duration*144)+1):
        u=2.*clock_fraction/(.15+math.sqrt(.0225+3.4*clock_fraction))
        f=(start+duration*clock_fraction)/.05
        key=int(f)
        b=f-key
        distance,lateral,travel=(keys[key,slot]*(1.-b)+keys[key+1,slot]*b)*.001
        v=((keys[key+1,slot]-keys[key-1,slot])*(1.-b)+(keys[key+2,slot]-keys[key,slot])*b)*.01
        tangent=v[0]*(1.+lateral/80.)
        a=(distance-half_straight)/80.
        yaw=a-math.atan2(v[1]*ease(0,.8,tangent),max(.1,tangent))
        bank=-.38*math.atan((tangent*tangent+v[1]*v[1])/(9.81*(80.+lateral)))
        actor=rotation(0.,math.degrees(yaw),math.degrees(bank))
        anchor=np.array([(80.+lateral)*math.sin(a),-(80.+lateral)*math.cos(a),0.])
        phase=math.tau*((travel/stride+7*.137)%1.)
        t=max(0.,(u-.047)/.953) if rear else u
        sp=window(.16,.37,.68,.88,u)
        down=window(.15,.37,.67,.89,t)
        held=window(.065,.160,.885,.982,t)
        tilt=down-.105*window(.365,.425,.425,.51,t)
        toss=window(.155,.283,.29,.408,t)
        bounce=window(.341,.408,.412,.48,t)
        pitch=(-141.*window(.149,.300,.312,.46,t)-28.*down+12.*bounce if rear else -12.*tilt-73.*toss+15.*bounce)
        roll=(-110.*tilt+19.*toss+10.*bounce if rear else 86.*tilt+19.*toss-12.*bounce)
        spin=rotation(pitch,(-15. if rear else 11.)*sp,roll)
        joined=rotation(1.2*math.cos(phase)*(1.-held),0.,2.*math.sin(phase)*(1.-held))
        q=spin@joined
        pivot=np.array([-.59 if rear else .50,0.,1.05])
        at=np.array([0.,0.,1.05])-joined[:,2]*1.05
        at[2]+=.0215*math.sin(2.*phase)*(1.-held)
        at=pivot+spin@(at-pivot)
        at[0]+=(-.29 if rear else .73)*sp+(-.39 if rear else .34)*toss
        at[0]+=(-.68 if rear else .68)*window(.052 if rear else .085,.164 if rear else .19,.790,.875,t)
        if rear:
            at[0]-=.26*window(.085,.145,.408,.50,t)+.12*window(.778,.806,.824,.861,t)
        at[1]+=(-.10 if rear else .03)*sp+(.90 if rear else .08)*down
        pts=vertices@q.T+at
        if rear:
            belt=np.array([-.40,0.,1.94])
            flex=rotation(-24.*toss+14.*bounce+2.8*math.sin(2.*phase)*(1.-held),0.,15.*toss-8.*bounce)
            pts=np.vstack([pts,(pilot-belt)@flex.T@q.T+belt@q.T+at])
        low=pts[:,2].min()
        dz=window(.095,.37,.68,.89,t)*(.0055-low)
        pts[:,2]+=dz+max(0.,.0055-(low+dz))+(.51 if rear else .07)*toss+(.10 if rear else .03)*bounce
        pts[:,0]-=1.636
        if float(pts[:,1].min())<left:
            left=float(pts[:,1].min());inward=[role,round(t,3),round(u,3)]
        right=max(right,float(pts[:,1].max()))
        projected=pts@actor.T+anchor
        offset_from_center=np.linalg.norm(projected[:,:2],axis=1)-80.
        margin=9.1-np.abs(offset_from_center)
        worst=int(margin.argmin())
        if margin[worst]<rail:
            rail=float(margin[worst]);edge=[role,round(u,3),round(lateral,3),round(offset_from_center[worst],3)]
        floor=min(floor,float(projected[:,2].min()))
report={"version":"1.7","source":Path(sys.argv[1]).name,"entrants":count,"slot":slot,"samples_per_second":144,"samples_per_part":round(duration*144)+1,"minimum_rail_clearance_cm":round(rail*100,3),"lowest_vertex_world_cm":round(floor*100,3),"lateral_envelope_cm":[round(left*100,2),round(right*100,2)]}
(project/"Saved/Workshop/closed-costume-sweep.json").write_text(json.dumps(report,indent=2)+"\n","utf8")
print(f"Split-shell vertex sweep at 144 Hz. Minimum rail clearance {rail*100:.2f} cm. Lowest vertex {floor*100:.2f} cm.")
print('Closest approach',edge)
print('Local lateral limits in centimetres',round(left*100,2),round(right*100,2),inward)
assert rail>0 and floor>-.025 and left>=-1.04 and right<=1.69
