"""Original sculpted fairground and cyclecar hardware, authored in metres."""
import json
import math
from pathlib import Path
from math import sin, cos, pi, tau
from make_park import Mesh

root=Path(__file__).resolve().parents[1]
out=root/'ArtSource/Encore'
out.mkdir(parents=True,exist_ok=True)

def save(mesh):
    assert mesh.faces and all(len(face)>=4 for face in mesh.faces)
    (out/(mesh.name+'.json')).write_text(json.dumps({'materials':mesh.slots,'faces':mesh.faces},separators=(',',':')),'utf8')

def tube(mesh,material,points,radius,sides=8):
    """Extrude a round welded tube along a path in 3D."""
    def norm(v):
        length=math.sqrt(sum(x*x for x in v))
        return tuple(x/length for x in v)
    def cross(a,b):
        return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
    rings=[]
    for i,p in enumerate(points):
        prev=points[max(0,i-1)]
        following=points[min(len(points)-1,i+1)]
        tangent=norm(tuple(b-a for a,b in zip(prev,following)))
        axis=(0,1,0) if abs(tangent[1])<.90 else (0,0,1)
        a=norm(cross(tangent,axis));b=cross(tangent,a)
        rings.append([tuple(p[k]+radius*(a[k]*cos(tau*j/sides)+b[k]*sin(tau*j/sides)) for k in range(3)) for j in range(sides)])
    for left,right in zip(rings,rings[1:]):
        for j in range(sides):
            n=(j+1)%sides
            mesh.face(material,[left[j],left[n],right[n],right[j]])
    mesh.face(material,list(reversed(rings[0])))
    mesh.face(material,rings[-1])

def wheel_section(m,profile,materials,n=48):
    """Lathe around the axle (Y). Profile contains lateral offset and rolling radius."""
    for idx,(a,b) in enumerate(zip(profile,profile[1:])):
        def pt(r,j):
            return (r[1]*cos(tau*j/n),r[0],r[1]*sin(tau*j/n))
        for j in range(n):
            m.face(materials[idx],[pt(a,j),pt(b,j),pt(b,j+1),pt(a,j+1)])

def rocker():
    m=Mesh('CoinBase')
    # Streamlined tambour with a chamfered kickboard, beading and four recessed castors.
    contours=[(.00,.84,.24),(.045,.95,.30),(.11,1.01,.315),(.17,.98,.305),(.19,.90,.268)]
    def rim(row,j):
        z,rx,ry=row;a=tau*j/32
        return (rx*math.copysign(abs(cos(a))**.5,cos(a)),ry*math.copysign(abs(sin(a))**.5,sin(a)),z)
    for k in range(len(contours)-1):
        for j in range(32):
            m.face(('Ink','Forest','Brass','Forest')[k],[rim(contours[k],j),rim(contours[k],j+1),rim(contours[k+1],j+1),rim(contours[k+1],j)])
    m.face('ClubCream',[rim(contours[-1],j) for j in range(32)])
    for side in (-1,1):
        for x in (-.78,-.5,-.22,.06,.34,.62,.82):
            m.beam('Brass',(x,side*.301,.112),(x,side*.318,.112),.021,12)
    save(m)
    m=Mesh('CoilColumn')
    pts=[(.13*cos(tau*4.5*i/80),.13*sin(tau*4.5*i/80),.27*i/80) for i in range(81)]
    tube(m,'Steel',pts,.028)
    m.beam('Brass',(0,0,-.02),(0,0,.015),.17,28)
    m.beam('Brass',(0,0,.256),(0,0,.285),.17,28)
    m.beam('Ink',(0,0,0),(0,0,.27),.037,12);save(m)
    m=Mesh('RockRail')
    for side in (-1,1):
        pts=[(-.96+1.92*i/40,side*.24,.13*(abs(i-20)/20)**2) for i in range(41)]
        tube(m,'CarrotWood',pts,.062,10)
        for x in (-.62,.64):
            m.beam('Brass',(x,side*.24,.04),(x,side*.21,.18),.047,12)
    for x in (-.68,.64):m.beam('Brass',(x,-.27,.08),(x,.27,.08),.033,12)
    save(m)
    m=Mesh('WindKey')
    m.beam('Steel',(0,0,-.22),(0,0,.22),.048,16)
    for side in (-1,1):
        pts=[(side*.165+.174*cos(tau*j/48),0,.25+.143*sin(tau*j/48)) for j in range(49)]
        tube(m,'Brass',pts,.042,10)
    m.beam('Brass',(0,0,-.15),(0,0,-.075),.114,24);save(m)
    m=Mesh('CoinChute')
    m.box('ClubGreen',(0,0,0),(.21,.12,.18))
    m.box('Brass',(0,0,.10),(.23,.147,.037))
    m.box('Ink',(0,0,.122),(.14,.029,.009))
    for side in (-1,1):m.beam('Brass',(-.07,side*.064,-.04),(.07,side*.064,-.04),.010,8)
    save(m)
    m=Mesh('ArcadeCoin')
    wheel_section(m,[(-.016,.001),(-.016,.087),(-.01,.097),(.01,.097),(.016,.087),(.016,.001)],['Brass','ClubSaffron','Brass','ClubSaffron','Brass'],36)
    for side in (-1,1):
        tube(m,'ClubCream',[(.059*cos(tau*j/32),side*.017,.059*sin(tau*j/32)) for j in range(33)],.006,6)
        m.beam('Ink',(0,side*.023,-.036),(0,side*.023,.036),.007,6)
    save(m)

def cyclecar():
    m=Mesh('RoadWheel')
    wheel_section(m,[(-.056,.201),(-.067,.240),(-.048,.275),(-.025,.286),(.025,.286),(.048,.275),(.067,.240),(.056,.201),(-.056,.201)],
                  ['Ink','GalleryShoe','Ink','GalleryShoe','Ink','GalleryShoe','Ink','Steel'])
    wheel_section(m,[(-.065,.185),(-.063,.21),(-.047,.216),(.047,.216),(.063,.21),(.065,.185),(-.065,.185)],['Steel','Brass','Steel','Brass','Steel','Ink'])
    m.beam('Brass',(0,-.081,0),(0,.081,0),.061,24)
    for j in range(14):
        angle=tau*j/14
        for side in (-1,1):
            m.beam('Steel',(.048*cos(angle+.25),side*.055,.048*sin(angle+.25)),(.192*cos(angle),side*.040,.192*sin(angle)),.009,6)
    save(m)
    m=Mesh('CycleHull')
    # A boat-tailed cyclecar cockpit. Open the centre for the horse and its saddlecloth.
    samples=[(-1.68,.07,.86,.78),(-1.46,.24,1.02,.73),(-1.14,.45,1.08,.71),(-.83,.53,1.03,.65),
             (-.50,.51,.81,.64),(-.12,.49,.77,.65),(.28,.47,.82,.66),(.60,.42,1.04,.70),(.90,.30,1.06,.74),(1.12,.07,.89,.78)]
    for side in (-1,1):
        for (x,w,z,b),(xx,ww,zz,bb) in zip(samples,samples[1:]):
            for k in range(5):
                def p(t,s):
                    px,y,top,base=s
                    return (px,side*(y*(.68+.32*sin(pi*t))+.065),base+(top-base)*t)
                pts=[p(k/5,(x,w,z,b)),p(k/5,(xx,ww,zz,bb)),p((k+1)/5,(xx,ww,zz,bb)),p((k+1)/5,(x,w,z,b))]
                m.face('ClubCream' if k==3 else 'Forest',pts if side<0 else pts[::-1])
            tube(m,'Brass',[p(1,(x,w,z,b)),p(1,(xx,ww,zz,bb))],.017)
        for x in (-1.16,-1.07,-.98,-.89):
            m.beam('Steel',(x,side*.48,.83),(x-.025,side*.47,.99),.013,7)
        for x in (.60,.69,.78):
            m.beam('Ink',(x,side*.43,.83),(x+.04,side*.40,.99),.013,6)
    for i,j in ((0,1),(1,2),(7,8),(8,9)):
        x,w,z,b=samples[i];xx,ww,zz,bb=samples[j]
        for k in range(12):
            def top(s,j):
                x,w,z,b=s
                t=(j-6)/6
                return (x,t*(.68*w+.065),z+.075*(1-t*t))
            m.face('ClubCream' if k in (5,6) else 'Forest',[top(samples[i],k),top(samples[j],k),top(samples[j],k+1),top(samples[i],k+1)])
    m.beam('Steel',(-1.12,-.50,.78),(-1.63,-.43,.94),.042,16)
    save(m)
    m=Mesh('AxleFork')
    for side in (-1,1):m.beam('Steel',(0,side*.09,0),(0,side*.108,-.46),.024,10)
    m.beam('Brass',(0,-.14,-.46),(0,.14,-.46),.032,12);save(m)
    m=Mesh('RelayPennon')
    tube(m,'Brass',[(0,0,0),(-.06,0,.42),(-.13,0,.58)],.014)
    for side in (-1,1):
        for j in range(9):
            def point(j,edge):
                t=j/9
                return (-.13-.48*t,side*.005+.045*sin(pi*t*2),.57-.12*t-.22*(1.-t)*edge)
            points=[point(j,0),point(j+1,0),point(j+1,1),point(j,1)]
            if j==8:points.pop(2)
            m.face('Red' if j%3 else 'ClubCream',points if side<0 else points[::-1])
    save(m)

def enamel_coat():
    from PIL import Image
    import numpy as np
    coat=Image.open(root/'ArtSource/RigLab/Textures/horse_white.png').convert('RGB')
    surface=np.asarray(coat,dtype=np.float32)/255.
    y,x=np.mgrid[0:surface.shape[0],0:surface.shape[1]]
    grain=np.sin(.079*x+2.4*np.sin(.019*y)+.35*np.sin(.039*x+.044*y))
    pores=np.sin(.63*x+.15*y+grain)
    shade=(.26+.74*np.mean(surface,axis=2))*(1.+.071*grain+.018*pores)
    pigment=np.array([220.,143.,59.])[None,None,:]
    pixels=np.clip(shade[:,:,None]*pigment,0,255).astype('uint8')
    Image.fromarray(pixels).save(out/'ClockworkCoat.png')

if __name__=='__main__':
    rocker();cyclecar();enamel_coat()
