"""Build editable, metre-space park mesh sources; the editor converts them into UStaticMesh assets."""
from pathlib import Path
from math import sin, cos, pi, sqrt, radians
from collections import defaultdict
import json

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "ArtSource" / "Stadium"
OUT.mkdir(parents=True, exist_ok=True)
layout = defaultdict(list)
inventory = {}
materials = {
    "Clay": [0.32, 0.18, 0.11, 0.95, 0],
    "Turf": [0.11, 0.22, 0.066, 0.91, 0],
    "Lawn": [0.07, 0.20, 0.042, 0.88, 0],
    "LawnLight": [0.08, 0.22, 0.047, 0.88, 0],
    "Ivory": [0.80, 0.78, 0.65, 0.41, 0.03],
    "Forest": [0.022, 0.103, 0.082, 0.43, 0.11],
    "Brass": [0.61, 0.39, 0.12, 0.31, 0.74],
    "Concrete": [0.31, 0.30, 0.26, 0.88, 0],
    "Steel": [0.19, 0.23, 0.23, 0.37, 0.73],
    "Canvas": [0.69, 0.65, 0.48, 0.89, 0],
    "Glass": [0.09, 0.16, 0.18, 0.20, 0.55],
    "Ink": [0.018, 0.025, 0.024, 0.55, 0],
    "Red": [0.49, 0.037, 0.018, 0.52, 0],
}
def add(a,b): return tuple(x+y for x,y in zip(a,b))
def sub(a,b): return tuple(x-y for x,y in zip(a,b))
def mul(a,s): return tuple(x*s for x in a)
def dot(a,b): return sum(x*y for x,y in zip(a,b))
def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def unit(v): return mul(v, 1/sqrt(dot(v,v)))
def rnd(v): return [round(n,5) for n in v]

class Mesh:
    def __init__(self,name):
        self.name, self.slots, self.faces = name, [], []
    def face(self, slot, points, uvs=None):
        if slot not in self.slots: self.slots.append(slot)
        if uvs is None:
            side=unit(sub(points[1],points[0]))
            normal=unit(cross(side,sub(points[2],points[0])))
            up=cross(normal,side)
            uvs=[(dot(p,side),dot(p,up)) for p in points]
        self.faces.append([self.slots.index(slot)] + [rnd((*p,*uv)) for p,uv in zip(points,uvs)])
    def box(self,slot,center,size):
        p=[add(center,(x*size[0]/2,y*size[1]/2,z*size[2]/2)) for z in (-1,1) for y in (-1,1) for x in (-1,1)]
        for face in ((0,2,3,1),(4,5,7,6),(0,1,5,4),(1,3,7,5),(3,2,6,7),(2,0,4,6)):
            self.face(slot,[p[i] for i in face])
    def beam(self,slot,a,b,r,n=10):
        axis=unit(sub(b,a))
        radial=unit(cross((0,1,0) if abs(axis[2])>.8 else (0,0,1),axis))
        other=cross(axis,radial)
        ring=[add(mul(radial,r*cos(2*pi*i/n)),mul(other,r*sin(2*pi*i/n))) for i in range(n)]
        for i in range(n):
            j=(i+1)%n
            self.face(slot,[add(a,ring[i]),add(a,ring[j]),add(b,ring[j]),add(b,ring[i])])
        for end,vec in ((a,ring[::-1]),(b,ring)):
            for i in range(1,n-1):
                self.face(slot,[add(end,vec[k]) for k in (0,i,i+1)])
    def save(self):
        assert self.faces and all(k in materials for k in self.slots)
        (OUT/(self.name+".json")).write_text(json.dumps({"materials":self.slots,"faces":self.faces},separators=(",",":")),encoding="utf8")
        inventory[self.name]=len(self.faces)
def place(name,x,y,z=0,yaw=0,sx=1,sy=1,sz=1):
    layout[name].append(rnd((x,y,z,yaw,sx,sy,sz)))
def track(station,lateral):
    r=80; h=(1200-2*pi*r)/4
    d=(station+h)%1200
    if d<2*h: x,y,a=-h+d,0,0
    elif d<2*h+pi*r:
        a=(d-2*h)/r
        x,y=h+r*sin(a),r-r*cos(a)
    elif d<4*h+pi*r: x,y,a=h-(d-2*h-pi*r),2*r,pi
    else:
        a=pi+(d-4*h-pi*r)/r
        x,y=-h+r*sin(a),r-r*cos(a)
    return x+lateral*sin(a), y-lateral*cos(a), a

def grounds():
    # 12 chunks keep bounds and texture-streaming distances local.
    for c in range(12):
        m=Mesh("Bend%02d"%c)
        ox,oy,_=track(c*100,0)
        for i in range(50):
            s=c*100+i*2
            for low,high,slot,height in ((-14,-9,"Turf",-.012),(-9,9,"Clay",0),(9,14,"Turf",-.012)):
                corners=[(s,low),(s,high),(s+2,high),(s+2,low)]
                pts=[(*track(d,l)[:2],height) for d,l in corners]
                m.face(slot,[(x-ox,y-oy,z) for x,y,z in pts],[(d/2,l/2) for d,l in corners])
        m.save();place(m.name,ox,oy)
    m=Mesh("Infield")
    limits=[-870,-320,*range(-304,321,16),870]
    for i,(lo,hi) in enumerate(zip(limits,limits[1:])):
        pts=[(lo,-660,-.035),(hi,-660,-.035),(hi,660,-.035),(lo,660,-.035)]
        m.face("Lawn" if i%2==0 else "LawnLight",pts,[(x/2,y/2) for x,y,z in pts])
    m.save();place(m.name,0,80)
    m=Mesh("RailBay")
    m.beam("Ivory",(0,0,.88),(1,0,.88),.068,12)
    m.beam("Forest",(0,0,.46),(1,0,.46),.029,8)
    m.save()
    m=Mesh("RailPost")
    m.box("Ivory",(0,0,.43),(.093,.11,.86))
    m.box("Forest",(0,0,.09),(.123,.142,.18));m.save()
    for side in (-9.1,9.1):
        for i in range(300):
            x,y,a=track(i*4,side); xx,yy,_=track(i*4+4,side)
            import math
            place("RailPost",x,y,0,a*180/pi)
            place("RailBay",x,y,0,math.degrees(math.atan2(yy-y,xx-x)),math.hypot(xx-x,yy-y))
    m=Mesh("PhotoStripe");m.box("Ivory",(0,0,.004),(.13,18,.008));m.save();place(m.name,0,0)
    m=Mesh("PhotoColumn")
    m.box("Forest",(0,0,2.18),(.34,.52,4.36))
    for i in range(16): m.box("Ivory" if i%2 else "Ink",(-.183,0,1.05+i*.15),(.032,.50,.15))
    m.box("Brass",(0,0,4.41),(.44,.62,.14))
    m.box("Steel",(0,-.36,3.41),(.31,.45,.24))
    m.beam("Ink",(0,-.59,3.41),(0,-.69,3.41),.077);m.save();place(m.name,0,-9.55);place(m.name,0,9.55,0,180)
def tribune():
    m=Mesh("StandBay")
    for row in range(11):
        y=-row*.88; z=.42+row*.42
        m.box("Concrete",(0,y,z/2),(7.98,.91,z))
        m.box("Ivory",(0,y+.43,z-.024),(7.98,.04,.046))
    # Repeating structural arches with a cantilevered canopy and triangulated truss.
    for x in (-3.85,):
        m.beam("Steel",(x,-9.35,0),(x,-9.05,8.30),.15,12)
        m.beam("Steel",(x,-8.85,7.5),(x,2.5,6.4),.103,10)
        m.beam("Steel",(x,-9.05,8.3),(x,2.5,6.4),.12,10)
        for j in range(7):
            t=j/7; q=(j+1)/7
            m.beam("Steel",(x,-9.05+11.55*t,8.3-1.9*t),(x,-8.85+11.35*q,7.5-1.1*q),.045,8)
    for j in range(12):
        ya=-9.55+j*1.05; yb=ya+1.05
        za=8.44-(ya+9.55)*.15;zb=za-.1575
        m.face("Canvas",[(-4,ya,za),(4,ya,za),(4,yb,zb),(-4,yb,zb)])
        m.face("Ivory",[(-4,yb,zb-.055),(4,yb,zb-.055),(4,ya,za-.055),(-4,ya,za-.055)])
        m.beam("Steel",(-4,ya,za-.09),(4,ya,za-.09),.062)
    m.box("Forest",(0,2.96,6.40),(8,.14,.38));m.box("Brass",(0,3.035,6.25),(8,.016,.035));m.save()
    m=Mesh("TerraceChair")
    # Continuous cupped seat and lumbar shell; raised edges catch the afternoon light.
    profile=[(.27,.31),(.22,.26),(.07,.223),(-.13,.235),(-.19,.31),(-.22,.46),(-.25,.61),(-.25,.65)]
    for j in range(len(profile)-1):
        for k in range(6):
            pts=[]
            for u,v in ((k,j),(k+1,j),(k+1,j+1),(k,j+1)):
                x=(u-3)*.073;y,z=profile[v]
                pts.append((x,y+.035*(x/.22)**2,z+.036*(x/.22)**2))
            m.face("Forest",pts)
            m.face("Forest",[(x,y-.010,z-.013) for x,y,z in reversed(pts)])
    for x in (-.15,.15): m.beam("Steel",(x,-.05,0),(x,-.05,.223),.023,8)
    m.save()
    for col in range(31):
        x=(col-15)*8;place("StandBay",x,-25)
        for row in range(11):
            for chair in range(12):
                place("TerraceChair",x-3.24+chair*.56,-25-row*.88,.42+row*.42)
    m=Mesh("StewardBox")
    m.box("Concrete",(0,0,2.05),(8.2,3.7,4.1))
    m.box("Glass",(0,0,5.45),(7.95,3.6,2.7))
    m.box("Forest",(0,0,6.85),(8.8,4.25,.33))
    for x in (-3.85,-2.57,-1.29,0,1.29,2.57,3.85):
        m.box("Ivory",(x,1.82,5.44),(.067,.095,2.6))
    m.box("Brass",(0,1.87,4.23),(8.05,.12,.11));m.save()
    place(m.name,0,-42,4.9);place(m.name,-98,185,0,180)
def furniture():
    m=Mesh("Windsock")
    m.beam("Steel",(0,0,0),(0,0,7.1),.042,10)
    for i in range(6):
        x=i*.31
        def edge(t,h):return (t,.10*sin(3.8*t),7.02-.10*t+h*(.70-.15*t))
        m.face("Forest" if i<4 else "Brass",[edge(x,0),edge(x+.31,0),edge(x+.31,-1),edge(x,-1)])
        m.face("Forest" if i<4 else "Brass",[edge(x,-1),edge(x+.31,-1),edge(x+.31,0),edge(x,0)])
    m.save()
    for i in range(20):place(m.name,-123+i*13,-38)
    m=Mesh("Stall")
    for y in (-.73,.73):
        m.box("Forest",(-1.8,y,1.18),(3.6,.09,2.36))
        m.beam("Steel",(-3.50,y,0),(-3.50,y,2.94),.065)
        m.beam("Steel",(0,y,0),(0,y,2.94),.065)
    m.box("Forest",(-1.78,0,2.86),(3.84,1.56,.20))
    m.box("Brass",(.095,0,2.86),(.07,1.56,.10));m.save()
    leaf=Mesh("GateLeaf")
    for z in (.63,1.67):
        leaf.beam("Ivory",(0,0,z),(0,.71,z),.039)
    for i in range(5):
        y=.028+i*.163
        leaf.beam("Steel",(0,y,.64),(0,y,1.67),.026,8)
    leaf.box("Forest",(0,.352,1.17),(.078,.70,.34))
    leaf.box("Brass",(.042,.352,1.08),(.012,.66,.037));leaf.save()
    dust=Mesh("HoofClods")
    for x,y,z,r in ((0,0,0,.022),(-.04,.023,.023,.015),(-.064,-.013,.018,.011)):
        pts=[(x-.9*r,y-.6*r,z),(x+.8*r,y-r,z+.12*r),(x+r,y+.65*r,z),(x-.54*r,y+r,z-.25*r),(x-.13*r,y,z+.83*r),(x+.12*r,y,z-.7*r)]
        for j in range(4):
            dust.face("Clay",[pts[j],pts[(j+1)%4],pts[4]])
            dust.face("Clay",[pts[(j+1)%4],pts[j],pts[5]])
    dust.save()
    # A stored starting gate, on the service spur; race gates are movable actors.
    for i in range(8):place(m.name,-23,-14.8-i*1.52)
    m=Mesh("MileMarker")
    m.beam("Ivory",(0,0,0),(0,0,2.65),.10,12)
    for z in (.42,.94,1.46,1.98):m.beam("Red",(0,0,z),(0,0,z+.24),.103,12)
    m.beam("Brass",(0,0,2.60),(0,0,2.72),.125,12);m.save()
    for s in range(100,1200,100):
        x,y,a=track(s,-9.55);place(m.name,x,y,0,a*180/pi)

if __name__=="__main__":
    grounds();tribune();furniture()
    from make_gallery import add_gallery
    add_gallery(Mesh,place,materials)
    from make_planting import add_planting
    add_planting(Mesh,place,materials,track)
    (OUT/"palette.json").write_text(json.dumps(materials,indent=2))
    (OUT/"layout.json").write_text(json.dumps(layout,separators=(",",":")))
    print(sum(inventory.values()),"source polygons;",sum(map(len,layout.values())),"instances;",len(inventory),"meshes")

