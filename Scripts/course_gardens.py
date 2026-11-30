"""Racecourse garden meshes and planting plan in metres; shared by import and coverage tests."""
import json
import math
import random
from collections import defaultdict
from pathlib import Path

from make_park import Mesh, track

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "ArtSource" / "EventField" / "Gardens"
NEW_MESHES = ("CourseHedgerow", "CourseSedges", "CourseWildflowers")
TREES = ("ParkOak", "ParkPoplar", "ParkPine")


def write_mesh(mesh):
    SOURCE.mkdir(exist_ok=True)
    file = SOURCE / (mesh.name + ".json")
    data = json.dumps({"materials": mesh.slots, "faces": mesh.faces}, separators=(",", ":"))
    if not file.exists() or file.read_text("utf8") != data:
        file.write_text(data, "utf8")


def hedgerow():
    # Retain the scanned oak leaf cards, UVs and branching. Fit the crown to a
    # field-edge hedge, rounding its shoulders and letting leafy sprays cover its foot.
    source = json.loads((ROOT/"ArtSource/Stadium/ParkOak.json").read_text("utf8"))
    result = Mesh("CourseHedgerow")
    for material, *vertices in source["faces"]:
        leaf = source["materials"][material] == "Plant_tree_oak_c"
        coords = []
        for x,y,z,u,v in vertices:
            if leaf:
                h = (z - 4.02) / 7.78
                coords.append((x*.43, y*.233, .055 + 1.53*max(0,h)**.76))
            else:
                coords.append((x*.36, y*.19, max(.015, z * .137)))
        result.face(source["materials"][material], coords, [(v[3],v[4]) for v in vertices])
    write_mesh(result)


def flower_heads(mesh, x, y, z, rng):
    for i in range(5):
        a = 2*math.pi*i/5 + rng.uniform(-.13,.13)
        c,s=math.cos(a),math.sin(a)
        mid=(x+.036*c,y+.036*s,z+.014)
        left=(mid[0]-.014*s,mid[1]+.014*c,mid[2])
        right=(mid[0]+.014*s,mid[1]-.014*c,mid[2])
        tip=(x+.052*c,y+.052*s,z+.007)
        mesh.face("MeadowCream",[(x,y,z),right,tip,left],[(.5,0),(1,.6),(.5,1),(0,.6)])


def grass_mesh(name, flowering):
    rng=random.Random(230501 if flowering else 856901)
    m=Mesh(name)
    for tuft in range(14 if flowering else 18):
        x,y=rng.uniform(-1.52,1.52),rng.uniform(-.60,.60)
        for blade in range(rng.randrange(6,13)):
            a=rng.uniform(0,math.tau)
            c,s=math.cos(a),math.sin(a)
            height=rng.uniform(.16,.42) if flowering else rng.uniform(.18,.62)
            bend=rng.uniform(.12,.43)
            width=rng.uniform(.012,.029)
            verts=[]
            for t,w in ((0,.76),(.46,1.0),(.79,.58)):
                d=bend*t*t
                cx,cy,cz=x+c*d,y+s*d,height*t
                verts.append(((cx-s*width*w,cy+c*width*w,cz),
                              (cx-.008*c,cy-.008*s,cz+.004),
                              (cx+s*width*w,cy-c*width*w,cz)))
            tip=(x+bend*c,y+bend*s,height)
            for k,(a0,a1) in enumerate(zip(verts,verts[1:])):
                t0,t1=(0,.47) if k==0 else (.47,.79)
                for col in range(2):
                    m.face("MeadowBlade",[a0[col],a0[col+1],a1[col+1],a1[col]],
                           [(col*.5,t0),((col+1)*.5,t0),((col+1)*.5,t1),(col*.5,t1)])
            for col in range(2):
                m.face("MeadowBlade",[verts[-1][col],verts[-1][col+1],tip],
                       [(col*.5,.79),((col+1)*.5,.79),(.5,1)])
        if flowering and tuft%2==0:
            top=(x+rng.uniform(-.12,.12),y+rng.uniform(-.08,.08),rng.uniform(.31,.54))
            m.beam("MeadowBlade",(x,y,.04),top,.009,4)
            flower_heads(m,*top,rng)
    write_mesh(m)


def planting_plan():
    rng=random.Random(1800439)
    rows=defaultdict(list)
    def plant(group,mesh,station,offset,yaw,sx,sy,sz):
        x,y,a=track(station,offset)
        rows[(group,mesh)].append([round(i,5) for i in (x,y,-.035,math.degrees(a)+yaw,sx,sy,sz)])
    # Preserve the public stand, service lane and exterior camera sightlines.
    # Groves have irregular gaps and repeat several neighbouring species.
    for i in range(145):
        station=(i*1200/145+rng.uniform(-3.8,3.8))%1200
        grandstand=station<146 or station>1053
        front=rng.uniform(53,67) if grandstand else rng.uniform(29,46)
        mesh=rng.choices(TREES,(5,3,3))[0]
        for j in range(rng.randrange(2,5)):
            scale=rng.uniform(.69,1.31)
            plant("Copse",mesh if j<2 else rng.choice(TREES),station+rng.uniform(-6,6),
                  front+5.2*j+rng.uniform(-2.5,2.5),rng.uniform(-180,180),scale,scale,scale*rng.uniform(.89,1.12))
    # A loose outer horizon closes distant views. The density setting removes
    # shadow work here while retaining layered silhouettes above the grandstand.
    for i in range(180):
        station=(i+.53)*1200/180+rng.uniform(-3,3)
        scale=rng.uniform(.85,1.49)
        plant("Woodland",rng.choice(TREES),station,rng.uniform(83,124),rng.uniform(0,360),
              scale,scale*rng.uniform(.90,1.1),scale*rng.uniform(.97,1.20))
    for i in range(51):
        station=245+i*13.5+rng.uniform(-3.,3.)
        if 542<station<658:continue  # far straight looks across the inner park
        k=rng.uniform(.69,1.03)
        plant("Copse",rng.choice(TREES),station,-rng.uniform(44,62),rng.uniform(0,360),k,k,k)
    for i in range(150):
        station=i*8+rng.uniform(-1.7,1.7)
        for inside in (False,True):
            loc=station%1200
            if inside and any(abs((loc-s+600)%1200-600)<7 for s in (147,317,632,850,1089)):continue
            if not inside and (loc<140 or loc>1058):continue
            for j in range(rng.randrange(1,4)):
                scale = rng.uniform(.71,1.32)
                side=(-1 if inside else 1)*rng.uniform(16.4,21.7)
                plant("Hedge","CourseHedgerow",station+2.4*j,side,rng.uniform(-42,42),
                      scale*rng.uniform(.83,1.24),scale,scale*rng.uniform(.7,1.0))
    for i in range(310):
        station=i*1200/310+rng.uniform(-1,1)
        for sign in (-1,1):
            for j in range(rng.randrange(1,4)):
                scale=rng.uniform(.78,1.54)
                kind="CourseWildflowers" if (i//9+sign)%6==0 and j==0 else "CourseSedges"
                plant("Meadow",kind,station+rng.uniform(-1.3,1.3),sign*rng.uniform(13.8,17.2),
                      rng.uniform(-64,64),scale,scale*rng.uniform(.84,1.2),scale*rng.uniform(.7,1.03))
    return rows


if __name__ == "__main__":
    hedgerow()
    grass_mesh("CourseSedges",False)
    grass_mesh("CourseWildflowers",True)
    for key,rows in sorted(planting_plan().items()): print(*key,len(rows))
