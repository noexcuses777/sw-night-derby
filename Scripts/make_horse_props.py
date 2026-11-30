"""Build stage hardware for the twelve reference-inspired entrants in metre units."""
import math
from pathlib import Path
from make_park import Mesh
import json
from math import sin,cos,pi,tau

dst=Path(__file__).resolve().parents[1]/"ArtSource/EventField/Geometry"
def save(m):
    (dst/(m.name+".json")).write_text(json.dumps(dict(materials=m.slots,faces=m.faces),separators=(",",":")),"utf8")
def hoop(m,x,ry,rz,zc,material,r,steps=24):
    for i in range(steps):
        a=tau*i/steps;b=tau*(i+1)/steps
        m.beam(material,(x,ry*cos(a),zc+rz*sin(a)),(x,ry*cos(b),zc+rz*sin(b)),r,6)
def barrel():
    m=Mesh("DrumBody")
    rings=[(-1.13,.395),(-1.09,.50),(-1.04,.508),(-.96,.475),(-.64,.475),(-.61,.509),(-.54,.514),
           (-.50,.478),(.27,.478),(.31,.518),(.38,.518),(.42,.473),(.75,.469),(.81,.509),(.88,.492),(.92,.415)]
    N=28
    for i in range(len(rings)-1):
        x,r=rings[i];xx,rr=rings[i+1]
        for j in range(N):
            a=tau*j/N;b=tau*(j+1)/N
            col="Steel" if i in (1,4,5,8,9,12,13) else "Forest" if i in (3,7,11) else "Ink"
            m.face(col,[(x,r*cos(a),1.01+r*sin(a)),(x,r*cos(b),1.01+r*sin(b)),
                        (xx,rr*cos(b),1.01+rr*sin(b)),(xx,rr*cos(a),1.01+rr*sin(a))])
    for x,r in (rings[0],rings[-1]):
        for i in range(N):
            a=tau*i/N;b=tau*(i+1)/N
            a0=(x,0,1.01);b0=(x,r*cos(a),1.01+r*sin(a));c0=(x,r*cos(b),1.01+r*sin(b))
            m.face("Steel",(a0,b0,c0) if x>0 else (a0,c0,b0))
        hoop(m,x,.37,.37,1.01,"Ink",.010,24)
    for x in (-.80,.59):
        hoop(m,x,.487,.487,1.01,"Brass",.014,24)
        for i in range(8):
            a=tau*(i+.5)/8;y=.497*cos(a);z=1.01+.497*sin(a)
            m.beam("Steel",(x-.012,y,z),(x+.012,y,z),.019,7)
    m.beam("Ink",(-1.14,0,1.19),(-1.49,0,.72),.045,6)
    for i in range(5):
        x=-.73+i*.30
        m.beam("Red",(x,0,1.485),(x-.12,0,1.70),.060,6)
    save(m)
def cape():
    m=Mesh("MatadorCloth")
    for i in range(12):
        for j in range(6):
            def P(i,j):
                t=i/12;v=j/6
                return (-.02-.88*v-.12*t,-.035-.68*t-.08*sin(pi*v),.08-.22*v+.16*sin(t*3*pi+v)*v)
            face=[P(i,j),P(i+1,j),P(i+1,j+1),P(i,j+1)]
            colour="Brass" if i in (0,11) or j==5 else "Red"
            m.face(colour,face);m.face("Red",face[::-1])
    m.beam("Ink",(0,0,0),(0,-.82,0),.019,8);save(m)
def derby_pad():
    m=Mesh("EquinePad")
    for s in (-1,1):
        for i in range(8):
            for j in range(6):
                def P(i,j):
                    t=i/8;v=j/6
                    return (-.41+.80*t,s*(.055+.39*sin(v*pi/2)),.04-.15*v-.26*v*v+.018*sin(pi*t))
                f=[P(i,j),P(i,j+1),P(i+1,j+1),P(i+1,j)]
                col="Brass" if i in (0,7) or j==5 else "Ink" if j<2 else "Red"
                m.face(col,f);m.face(col,f[::-1])
    save(m)
def paper():
    m=Mesh("Petal")
    for j in range(6):
        a=tau*j/6;c,s=cos(a),sin(a)
        points=((0,0,0),(.046*c-.029*s,.046*s+.029*c,.024),(.078*c,.078*s,.032),(.046*c+.029*s,.046*s-.029*c,.024))
        m.face("Red",points);m.face("Red",points[::-1])
    save(m)
barrel();cape();derby_pad();paper()
