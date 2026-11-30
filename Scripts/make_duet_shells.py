"""Cut a closed horse costume at its concealed waist collar and fit the race number."""
from math import cos, sin, pi, tau, radians
from pathlib import Path
import json
import numpy as np
from make_park import Mesh

root=Path(__file__).resolve().parents[1]
out=root/"ArtSource/DuetHorse"
# Longitudinal stations of the bent-wood form: breadth, top, belly.
profile=[(-1.21,.07,1.49,.94),(-1.15,.25,1.65,.77),(-1.04,.39,1.78,.64),
         (-.89,.49,1.85,.55),(-.66,.505,1.88,.535),(-.43,.50,1.87,.55),
         (-.24,.475,1.855,.565),(.0,.47,1.87,.555),(.17,.485,1.90,.545),
         (.38,.50,1.945,.535),(.56,.505,1.96,.52),(.72,.48,1.955,.55),
         (.82,.435,1.93,.64),(.91,.345,1.89,.77),(.99,.25,1.83,.96),(1.035,.09,1.72,1.16)]
segments=32
seam=.115

def section(x):
    for a,b in zip(profile,profile[1:]):
        if a[0]-.00001<=x<=b[0]+.00001:
            t=(x-a[0])/(b[0]-a[0])
            return [v+(w-v)*t for v,w in zip(a[1:],b[1:])]
    raise ValueError(x)

def point(x,angle,inset=0):
    w,top,bottom=section(x)
    h=(top-bottom)*.5
    return (x,(w-inset)*cos(angle),(top+bottom)*.5+(h-inset)*sin(angle))

def shell(m,lo,hi,feet_start,feet_end):
    xs=sorted({lo,hi,feet_start,feet_end,*[p[0] for p in profile if lo<p[0]<hi]})
    edges={}
    for x,xx in zip(xs,xs[1:]):
        for j in range(segments):
            if feet_start<=x<feet_end and 17<=j<=30:continue
            a,b=j*tau/segments,(j+1)*tau/segments
            front=[point(x,a),point(x,b),point(xx,b),point(xx,a)]
            inner=[point(x,a,.018),point(x,b,.018),point(xx,b,.018),point(xx,a,.018)]
            # One continuous UV axis over both halves keeps the brown outer
            # skin continuous at the waist. The matching overlap conceals the cut.
            uv=[(x,a/pi),(x,b/pi),(xx,b/pi),(xx,a/pi)]
            m.face("GalleryBrown" if 18<=j<=29 else "GalleryOchre",front,uv)
            m.face("Canvas",inner[::-1],uv[::-1])
            for k in range(4):
                v,w=front[k],front[(k+1)%4]
                key=lambda p:tuple(round(c,5) for c in p)
                if (key(w),key(v)) in edges:
                    del edges[key(w),key(v)]
                else:
                    edges[key(v),key(w)]=(v,w,inner[k],inner[(k+1)%4])
    for v,w,c,d in edges.values():
        m.face("Canvas",[w,v,c,d])
    end=lo if lo<0 else hi
    # Closed chest and rump; the two internal stiffener hoops remain visible
    # through the belly openings and through the split on the turf.
    for j in range(segments):
        a,b=j*tau/segments,(j+1)*tau/segments
        centre=(end,0,sum(section(end)[1:])*.5)
        v,w=point(end,a),point(end,b)
        m.face("GalleryOchre",[centre,v,w][::(1 if end==hi else -1)])
    for x in (lo+.028,hi-.03):
        for j in range(segments):
            if feet_start<=x<=feet_end and 17<=j<=30:continue
            a,b=j*tau/segments,(j+1)*tau/segments
            m.beam("Canvas",point(x,a,.032),point(x,b,.032),.016,6)
    centre=.50 if lo>0 else -.59
    for s in (-1,1):
        m.beam("AttachLeather",(centre-.16,s*.286,1.13),(centre+.19,s*.286,1.13),.022,8)
        for x in (centre-.16,centre+.19):
            m.beam("Canvas",(x,s*.286,1.13),(x,s*.392,1.28),.018,7)

def import_form(m,name):
    data=json.loads((out/(name+".json")).read_text())
    for index,*corners in data["faces"]:
        m.face(data["materials"][index],[p[:3] for p in corners],[p[3:] for p in corners])

front,rear=Mesh("DuetFront"),Mesh("DuetRear")
shell(front,seam,profile[-1][0],seam,.83)
shell(rear,profile[0][0],seam,-.98,seam)
import_form(front,"FaceCast")
# A shingled cuff overlaps the hidden joint by 18 mm. It travels with
# the front half in the crash, exposing the hoop and the unpainted lining.
for j in range(segments):
    if 17<=j<=30:continue
    a,b=j*tau/segments,(j+1)*tau/segments
    front.face("GalleryOchre",[point(seam-.018,a,-.0035),point(seam-.018,b,-.0035),
                               point(seam+.017,b,-.0035),point(seam+.017,a,-.0035)])
# A black-brown tail of individual curled fabric strips tied to the rump.
for i in range(13):
    f=(i-6)/6
    nodes=[(-1.10,.06*f,1.61),(-1.23,.085*f,1.55),(-1.33,.105*f,1.36),
           (-1.36,.125*f,1.13),(-1.405-.035*cos(i),.14*f,.92+.055*sin(i))]
    for a,b in zip(nodes,nodes[1:]):
        rear.beam("AttachLeather" if i%4 else "GalleryBrown",a,b,.022,7)

# The saddle and both ironstraps are fixed to the rear half under the stuffed rider.
for j in range(16):
    a,b=(-.5+j/16)*2.26,(-.5+(j+1)/16)*2.26
    for x,xx in ((-.77,-.46),(-.46,-.25),(-.25,-.055)):
        def seat(k,angle):
            yy=sin(angle);h=(1.-.23*abs(yy))*.052
            px,py,pz=point(k,pi/2-angle,-.012)
            return px,py,pz+h
        rear.face("AttachLeather",[seat(x,a),seat(xx,a),seat(xx,b),seat(x,b)])
for sign in (-1,1):
    x=-.30
    for a,b in zip([(x,sign*.26,1.90),(x+.12,sign*.45,1.71),(x+.07,sign*.53,1.48)],
                   [(x+.12,sign*.45,1.71),(x+.07,sign*.53,1.48),(x+.01,sign*.57,1.44)]):
        rear.beam("AttachLeather",a,b,.016,7)
    rear.beam("Brass",(x-.06,sign*.57,1.43),(x+.075,sign*.57,1.43),.012,7)
# A continuous leather rein deforms along the two live splines. It hangs
# from the bit when the costume separates and is picked up on recovery.
rein=Mesh("DuetRein")
for i in range(16):
    for j in range(8):
        a,b=j*tau/8,(j+1)*tau/8
        def edge(x,t): return (x,.009*cos(t),.009*sin(t))
        rein.face("AttachLeather",[edge(i/16,a),edge(i/16,b),edge((i+1)/16,b),edge((i+1)/16,a)])

def write(m):
    src={"materials":m.slots,"faces":m.faces}
    (out/(m.name+".json")).write_text(json.dumps(src,separators=(",",":")),"utf8")
    return src

def vertices(data):
    return np.array(sorted({tuple(p[:3]) for f in data["faces"] for p in f[1:]}))

def support(v):
    # Support points for all allowed pitch/roll directions, including the saddle puppet.
    angles=[(radians(e),radians(a)) for e in range(-90,91,3) for a in range(0,360,6)]
    axes=np.array([(cos(e)*cos(a),cos(e)*sin(a),sin(e)) for e,a in angles])
    ids=set()
    for batch in np.array_split(axes,32):
        ids.update(np.argmax(v@batch.T,axis=0).tolist())
    return v[sorted(ids)]

front_data,rear_data=write(front),write(rear)
write(rein)
rear_shape=vertices(rear_data)
pilot_shape=np.vstack([vertices(json.loads((out/(part+".json")).read_text()))
                       for part in ("DuetPilot","DuetPilotHead")])
front_points=vertices(front_data)
nose=front_points[front_points[:,0].argmax()]
header="// Generated by Scripts/make_duet_shells.py. Mesh local centimetres.\n"
for label,cloud in (("FrontSupport",front_points),("RearSupport",rear_shape),("PilotSupport",pilot_shape)):
    pts=support(cloud)
    header+="constexpr double "+label+"[][3] = {\n"+",\n".join(
        "    {"+", ".join(f"{100*n:.4f}" for n in row)+"}" for row in pts)+"\n};\n"
header+=f"constexpr double CostumeTip[] = {{{100*nose[0]:.4f},{100*nose[1]:.4f},{100*nose[2]:.4f}}};\n"
(root/"Source/OddDerby/DerbyDuetSupport.inl").write_text(header,"utf8")
print("Closed shell, saddle figure, support points",len(front.faces),len(rear.faces),nose)
