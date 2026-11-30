"""Author the festival costume, individual stage props and mown racecourse in metre space."""
from math import sin,cos,pi,tau
import json
from pathlib import Path
from make_park import Mesh,track

out=Path(__file__).resolve().parents[1]/"ArtSource/EventField/Geometry"
out.mkdir(exist_ok=True,parents=True)

def save(m):
    path=out/(m.name+".json")
    data=json.dumps(dict(materials=m.slots,faces=m.faces),separators=(",",":"))
    if not path.exists() or path.read_text("utf8")!=data:path.write_text(data,"utf8")

def hull(m,rings,mat,facets=16):
    # Sections normal to X; the garment silhouette is shaped by the sleeve ribs.
    pts=[[(x,ry*cos(tau*i/facets),z+rz*sin(tau*i/facets)) for i in range(facets)] for x,z,ry,rz in rings]
    for j in range(len(pts)-1):
        for i in range(facets):
            k=(i+1)%facets
            m.face(mat(j,i) if callable(mat) else mat,[pts[j][i],pts[j][k],pts[j+1][k],pts[j+1][i]])
    for ring,direction in ((pts[0],-1),(pts[-1],1)):
        for i in range(1,len(ring)-1):
            tri=[ring[0],ring[i],ring[i+1]]
            m.face("Canvas" if callable(mat) else mat,tri[::direction])

def lathe(m,center,profile,material,n=18):
    x,y,z=center
    rings=[[(x+r*cos(tau*i/n),y+r*sin(tau*i/n),z+h) for i in range(n)] for h,r in profile]
    for a,b in zip(rings,rings[1:]):
        for i in range(n):
            k=(i+1)%n;m.face(material,[a[i],a[k],b[k],b[i]])
    for a,zsign in ((rings[0],-1),(rings[-1],1)):
        for i in range(1,n-1):m.face(material,[a[0],a[i],a[i+1]][::zsign])

def prism(m,coords,thickness,mat):
    rings=[[(x,side*thickness*.5,z) for x,z in coords] for side in (-1,1)]
    for side,r in enumerate(rings):
        for i in range(1,len(r)-1):m.face(mat,[r[0],r[i],r[i+1]][::(1 if side==0 else -1)])
    for i in range(len(coords)):
        j=(i+1)%len(coords);m.face(mat,[rings[0][i],rings[1][i],rings[1][j],rings[0][j]])

def diamond(m,c,rx,ry,rz,mat):
    x,y,z=c;p=[(x+rx,y,z),(x,y+ry,z),(x-rx,y,z),(x,y-ry,z)]
    for i in range(4):
        j=(i+1)%4;m.face(mat,[(x,y,z+rz),p[i],p[j]]);m.face(mat,[(x,y,z-rz),p[j],p[i]])

def costume():
    b=Mesh("ParadeBody")
    rings=[(-1.15,.91,.18,.30),(-.98,.99,.36,.56),(-.76,1.06,.50,.62),(-.51,1.06,.52,.62),
           (-.22,1.04,.48,.58),(.02,1.03,.45,.56),(.29,1.05,.46,.61),(.57,1.03,.47,.65),(.83,1.03,.38,.55),(.94,1.06,.23,.42)]
    hull(b,rings,lambda j,i:("Canvas","Ivory","Canvas","Red")[j%4] if i>=8 else ("Canvas" if j%3 else "Red"),12)
    for x,z,ry,rz in rings[2:-2:2]:
        for i in range(12):
            a=tau*i/12;c=tau*(i+1)/12
            b.beam("Brass",(x,(ry+.008)*cos(a),z+(rz+.008)*sin(a)),(x,(ry+.008)*cos(c),z+(rz+.008)*sin(c)),.014,5)
    for j in range(6):
        x=-.8+j*.3
        b.beam("Red",(x,.0,1.62),(x-.12,.0,1.83),.072,5)
    b.beam("Ink",(-1.06,0,1.13),(-1.42,0,.80),.068,7)
    b.beam("Red",(-1.4,0,.83),(-1.50,0,.63),.115,5);save(b)
    h=Mesh("ParadeHead")
    hull(h,[(.15,.06,.20,.27),(.44,.32,.26,.42),(.60,.48,.23,.33),(.81,.42,.23,.25),(1.02,.31,.21,.17),(1.10,.33,.15,.12)],"Canvas",8)
    for s in (-1,1):
        h.beam("Red",(.43,.15*s,.69),(.35,.24*s,1.0),.064,4)
        h.beam("Ink",(.67,.231*s,.52),(.67,.25*s,.52),.065,12)
        h.beam("Ivory",(.688,.255*s,.537),(.688,.262*s,.537),.017,8)
        h.beam("Red",(.77,.225*s,.49),(1.01,.19*s,.33),.018,6)
    save(h)
    leg=Mesh("ParadeLeg")
    for j,(z,r) in enumerate([(0,.092),(.11,.098),(.22,.108),(.33,.12)]):
        lathe(leg,(0,0,z),[(0,r),(.106,r*.95)],"Ink" if j%2 else "Ivory",10)
    hull(leg,[(-.11,.075,.065,.055),(-.055,.077,.106,.063),(.11,.075,.123,.068),(.22,.065,.085,.05)],"Red",10)
    save(leg)

def accessories():
    badge=Mesh("SaddleNumber")
    badge.box("Brass",(0,0,0),(.56,.034,.41));badge.box("Ivory",(0,0,.003),(.531,.039,.383))
    for x in (-.231,.231):badge.beam("Ink",(x,-.022,.137),(x,.022,.137),.015,8)
    save(badge)
    for name,mat in (("GoldBeat","Brass"),("MeadowTurf","Turf")):
        v=Mesh(name)
        if name=="MeadowTurf":
            for i in range(4):diamond(v,(i*.018,(-1)**i*.019,.023+i*.008),.027,.013,.049,mat)
        else:diamond(v,(0,0,0),.072,.058,.105,mat)
        save(v)

def grounds():
    for chunk in range(12):
        m=Mesh("FestivalTurf%02d"%chunk);ox,oy,_=track(chunk*100,0)
        for i in range(50):
            s=chunk*100+i*2
            for l,h,mat,z in [(-14,-9,"Turf",-.012),(-9,-8.35,"Turf",0),(-8.35,8.35,"Lawn" if (s//12)%2 else "LawnLight",0),(8.35,9,"Turf",0),(9,14,"Turf",-.012)]:
                corners=[(s,h),(s+2,h),(s+2,l),(s,l)]
                pts=[track(q,side)[:2] for q,side in corners]
                m.face(mat,[(x-ox,y-oy,z) for x,y in pts],[(q/2,side/2) for q,side in corners])
        save(m)
    flowers=Mesh("TerracePlanter");flowers.box("Ivory",(0,0,.23),(2.8,.65,.46))
    flowers.box("Concrete",(0,0,.46),(2.86,.70,.06))
    flowers.box("Turf",(0,0,.50),(2.74,.59,.03))
    for i in range(45):
        x=-1.25+(i//3)*.176+.025*sin(i*4.1)
        y=(i%3-1)*.16+.027*cos(i*1.7);top=.642+.07*(.5+.5*sin(i*3.6))
        for j in range(5):
            a=tau*j/5+i*1.97
            # A creased, curved leaf catches daylight on two faces.
            f=.095+.035*(.5+.5*cos(i+j));c,s=cos(a),sin(a)
            base=(x,y,.513);tip=(x+f*c,y+f*s,top-.015)
            mid=(x+f*c*.52,y+f*s*.52,top-.028)
            left=(mid[0]-.037*s,mid[1]+.037*c,mid[2]-.025)
            right=(mid[0]+.037*s,mid[1]-.037*c,mid[2]-.025)
            for tri in ((base,left,mid),(mid,left,tip),(base,mid,right),(mid,tip,right)):
                flowers.face("Forest",tri);flowers.face("Forest",tri[::-1])
        cx=x+.024*cos(i*2.7);cy=y+.028*sin(i*3.1)
        flowers.beam("Forest",(x,y,.51),(cx,cy,top),.007,4)
        colour=("Ivory","Red","Ivory","Red","Brass")[i%5]
        for j in range(6):
            a=tau*j/6+i*.34;c,s=cos(a),sin(a)
            mid=(cx+.037*c,cy+.037*s,top+.020)
            l=(mid[0]-.019*s,mid[1]+.019*c,mid[2])
            r=(mid[0]+.019*s,mid[1]-.019*c,mid[2])
            tip=(cx+.054*c,cy+.054*s,top+.011);base=(cx,cy,top)
            flowers.face(colour,(base,r,tip,l));flowers.face(colour,(base,l,tip,r))
        lathe(flowers,(cx,cy,top),[(0,.009),(.008,.012),(.013,.007)],"Brass",6)
    save(flowers)
    den=Mesh("BroadcastShelter");den.box("Concrete",(0,0,.22),(5.6,3.3,.44))
    den.box("Forest",(-.06,0,1.02),(5.4,3.16,1.22))
    for x in (-2.61,-1.33,0,1.33,2.61):
        for y in (-1.45,1.45):den.beam("Steel",(x,y,1.45),(x,y,3.14),.045,8)
    den.box("Canvas",(0,0,3.12),(5.98,3.75,.18))
    for i in range(9):
        den.box("Red" if i%2 else "Ivory",(-2.64+i*.66,-1.83,3.015),(.6,.05,.22))
    save(den)
    flag=Mesh("FestivalPennants");flag.beam("Ivory",(0,0,0),(0,0,4.3),.045,10)
    for i in range(6):
        a=i*.24;b=(i+1)*.24
        flag.beam("Brass",(a,.06*sin(a*2),4.22-.13*a),(b,.06*sin(b*2),4.22-.13*b),.009,5)
        p=[(a,.06*sin(a*2),4.20-.13*a),(b,.06*sin(b*2),4.20-.13*b),((a+b)/2,.065,3.89-.13*a)]
        flag.face("Red" if i%2 else "Ivory",p);flag.face("Red" if i%2 else "Ivory",p[::-1])
    save(flag)

costume();accessories();grounds()
