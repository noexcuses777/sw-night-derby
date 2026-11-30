"""Author the masked mare's and two pompadour thoroughbreds' fitted tack. Units: metres; +X forward."""
from math import cos, sin, sqrt, pi, tau
from pathlib import Path
import json
import struct
import zlib
from make_park import Mesh, add, sub, mul, cross, unit

OUT = Path(__file__).resolve().parents[1] / 'ArtSource/EventField/Geometry'


def tube(mesh, slot, points, radius, sides=8):
    """Parallel cross-sections keep the pipe continuous around a curved grip or braid."""
    if isinstance(radius, (float, int)):
        radius = [radius] * len(points)
    rings = []
    for i, point in enumerate(points):
        direction = unit(sub(points[min(i + 1, len(points) - 1)], points[max(0, i - 1)]))
        guide = (0,1,0) if abs(direction[1]) < .86 else (0,0,1)
        a = unit(cross(direction, guide))
        b = cross(direction, a)
        rings.append([add(point, add(mul(a, radius[i]*cos(tau*j/sides)), mul(b, radius[i]*sin(tau*j/sides)))) for j in range(sides)])
    for lo, hi in zip(rings, rings[1:]):
        for j in range(sides):
            k = (j+1) % sides
            mesh.face(slot, [lo[j],lo[k],hi[k],hi[j]])
    for row, order in [(rings[0], -1), (rings[-1], 1)]:
        for j in range(1,sides-1):
            mesh.face(slot,[row[0],row[j],row[j+1]][::order])


def shell(mesh, sections, segments, material, curved_uv=False):
    loops = [[(x,ry*cos(tau*j/segments),z+rz*sin(tau*j/segments)) for j in range(segments)]
             for x,z,ry,rz in sections]
    for i, (a,b) in enumerate(zip(loops,loops[1:])):
        for j in range(segments):
            k=(j+1)%segments
            uv = None
            if curved_uv:
                low,high=i/(len(loops)-1),(i+1)/(len(loops)-1)
                uv=[(low,j/segments),(low,(j+1)/segments),(high,(j+1)/segments),(high,j/segments)]
            mesh.face(material(i,j),[a[j],a[k],b[k],b[j]],uv)
    for end,turn in [(loops[0],-1),(loops[-1],1)]:
        for j in range(1,segments-1):
            mesh.face(material(0,j),[end[0],end[j],end[j+1]][::turn])


def rose_mask():
    # Pivot at the PhotoNose marker, two open eye cups and a narrow joining noseband.
    m=Mesh('RoseMask')
    for side in (-1,1):
        def eye(t,outer):
            c,s=cos(t),sin(t)
            x=-.304+(.198 if outer else .076)*c-.026*s
            z=.227+(.140 if outer else .055)*s-.050*c
            y=(.126+.018*(1-c*c)+.011*s)*side
            return (x,y,z)
        for j in range(40):
            a,b=tau*j/40,tau*(j+1)/40
            face=[eye(a,True),eye(b,True),eye(b,False),eye(a,False)]
            m.face('Red',face[::side])
            m.face('Red',face[::-side])
        for outer,slot,r in [(True,'Ink',.0043),(False,'Brass',.0038)]:
            tube(m,slot,[eye(tau*j/40,outer) for j in range(41)],r,6)
        tube(m,'Red',[(-.485,.133*side,.30),(-.505,.126*side,.40),(-.48,.099*side,.44),(-.455,.045*side,.46)],.017)
        tube(m,'Ink',[(-.18,.131*side,.173),(-.118,.114*side,.121),(-.086,.093*side,.097)],.012)
        # A stamped four-petal brass rosette at each brow.
        for j in range(4):
            a=tau*j/4
            center=(-.416+.013*cos(a),.15*side,.287+.013*sin(a))
            m.beam('Brass',add(center,(0,-.004,0)),add(center,(0,.004,0)),.010,10)
    tube(m,'Red',[(-.080,.091*cos(pi*j/22),.024+.083*sin(pi*j/22)) for j in range(23)],.012,10)
    return m


def cuff():
    # Pivot on the hoof; the wraps leave small open diamonds and expose the coat beneath.
    m=Mesh('RoseWrap')
    def p(z,a,lift=0):
        r=.063+.013*(z/.31)+lift
        return (-.014*z/.31+r*cos(a),r*.82*sin(a),z)
    for sign in (-1,1):
        for j in range(5):
            phase=j*tau/5
            tube(m,'Ink',[p(.082+.245*i/22, phase+sign*.96*pi*i/22) for i in range(23)],.004,6)
    for top,slot,w in [(.083,'Red',.011),(.310,'Red',.010),(.326,'Brass',.004)]:
        tube(m,slot,[p(top,tau*j/32,.002) for j in range(33)],w,8)
    return m


def quiff(gold):
    # Pivot at the poll between the ears. A swept continuous forelock with separate curved strand ridges.
    m=Mesh('GoldRegent' if gold else 'RegentMane')
    sections=[(-.53,.038,.019,.018),(-.44,.085,.050,.052),(-.31,.110,.095,.093),
              (-.16,.151,.128,.137),(.015,.200,.151,.162),(.155,.239,.166,.163),
              (.258,.259,.141,.142),(.329,.262,.099,.095),(.363,.246,.054,.059),(.359,.227,.015,.019)]
    base='Canvas' if gold else 'Ink'
    shell(m,sections,28,lambda _i,_j:base,curved_uv=True)
    for j in range(26):
        a=tau*j/26; strand=[]
        for i,(x,z,ry,rz) in enumerate(sections[1:-1],1):
            t=i/(len(sections)-1);q=a+.28*sin(t*pi)+.11*t
            strand.append((x,(ry+.002)*cos(q),z+(rz+.002)*sin(q)))
        tube(m,'Brass' if gold and j%4==1 else base,strand,[.002,.005,.009,.010,.008,.006,.003,.0013],7)
    for side in (-1,1):
        curl=[(.245+.082*cos(-.45+1.65*pi*j/24),side*(.120-.0017*j),.255+.077*sin(-.45+1.65*pi*j/24)) for j in range(25)]
        tube(m,'Brass' if gold else 'Ink',curl,[.015-.00045*j for j in range(25)],8)
    return m


def handlebars():
    # Pivot at the withers, fork rises above the front of the saddle.
    m=Mesh('HighBars')
    for side in (-1,1):
        points=[(-.02,side*.11,0),(.049,side*.122,.047),(.11,side*.14,.134),
                (.155,side*.159,.28),(.143,side*.208,.41),(.104,side*.261,.456),
                (.005,side*.310,.447),(-.12,side*.353,.422)]
        tube(m,'Steel',points,.014,12)
        a,b=points[-2:]
        tube(m,'Ink',[add(a,mul(sub(b,a),i/12)) for i in range(13)],[.0205+.0015*cos(i*pi) for i in range(13)],12)
        tube(m,'Brass',[(.037,.291*side,.444),(.020,.33*side,.420),(-.055,.357*side,.393)],.007)
        tube(m,'Ink',[(.02,.31*side,.431),(.105,.25*side,.29),(.122,.145*side,.16),(.066,.104*side,.008)],.0045)
    tube(m,'Steel',[(.005,-.14,.025),(.017,0,.040),(.005,.14,.025)],.017,12)
    return m


def fairing():
    # A single curved lacquered side pod. Instantiate twice behind the jockey, mirrored on Y.
    m=Mesh('TurboFairing')
    sections=[(-.54,.075,.051,.065),(-.46,.083,.083,.095),(-.31,.095,.110,.129),
              (-.05,.10,.141,.162),(.13,.093,.13,.143),(.275,.073,.096,.102),(.359,.047,.016,.032)]
    shell(m,sections,24,lambda _i,j:'Ivory' if j in (0,11,12,23) else 'Red')
    for side in (-1,1):
        def cross_section(x):
            a,b=next((a,b) for a,b in zip(sections,sections[1:]) if a[0]<=x<=b[0])
            w=(x-a[0])/(b[0]-a[0])
            return tuple(v+(u-v)*w for v,u in zip(a,b))
        # End both piping runs at the number quilt. Its painted face has
        # clear space across the whole outer panel on the two mirrored pods.
        for bounds in ((-.54,-.288),(.188,.359)):
            run=[cross_section(bounds[0]),*(s for s in sections if bounds[0]<s[0]<bounds[1]),cross_section(bounds[1])]
            tube(m,'Brass',[(x,side*(ry+.002),z+.017) for x,z,ry,rz in run],.0055)
        for x in (-.437,-.394,-.351):
            vent=[]
            for xx,rise in ((x-.012,.021),(x+.010,.055)):
                _,cz,ry,rz=cross_section(xx)
                vent.append((xx,side*(ry*sqrt(1-(rise/rz)**2)+.002),cz+rise))
            tube(m,'Ink',vent,.0065)
    # Concentric exhaust rim with dark center, plus a short tailfin.
    def rim(x,ry,rz,z):
        return [(x,ry*cos(tau*j/30),z+rz*sin(tau*j/30)) for j in range(31)]
    tube(m,'Steel',rim(-.545,.048,.059,.077),.009,9)
    ring=rim(-.546,.042,.052,.077)
    for a,b in zip(ring,ring[1:]):m.face('Ink',[(-.549,0,.077),a,b])
    fin=[(-.45,.13),(-.41,.31),(-.36,.35),(-.13,.224),(.014,.184),(.03,.149)]
    lo=[(x,-.014,z) for x,z in fin];hi=[(x,.014,z) for x,z in fin]
    for i in range(1,len(lo)-1):m.face('Red',[lo[0],lo[i],lo[i+1]]);m.face('Red',[hi[0],hi[i+1],hi[i]])
    for i in range(len(lo)):
        k=(i+1)%len(lo);m.face('Brass',[lo[i],hi[i],hi[k],lo[k]])
    return m


def mane_images():
    # Tiling filament ridges and longitudinal flow across the loft's continuous UV.
    width,height=512,256
    images={name:bytearray() for name in ('BlackFiber','HoneyFiber','FiberNormal','FiberRoughness')}
    def ridges(x,y):
        flow=y+.013*sin(tau*x)+.004*sin(tau*(2*x+3*y))
        return .45*sin(tau*(63*flow+0.2*sin(tau*(9*y-x))))+.32*cos(tau*(39*flow+2*x))+.18*sin(tau*(109*flow-x))
    for iy in range(height):
        for pixels in images.values():pixels.append(0)
        for ix in range(width):
            x,y=ix/width,iy/height
            h=ridges(x,y);glint=.5+.5*cos(tau*(4*y+x))
            dark=(41+16*h+4*glint,34+13*h+3*glint,37+14*h+4*glint)
            honey=(188+28*h+9*glint,133+32*h+12*glint,61+30*h+13*glint)
            dx=(ridges(x+1/width,y)-ridges(x-1/width,y))*.34
            dy=(ridges(x,y+1/height)-ridges(x,y-1/height))*.32
            nz=sqrt(1+dx*dx+dy*dy)
            normal=(127.5*(1-dx/nz),127.5*(1-dy/nz),127.5*(1+1/nz))
            rough=151-16*h-13*glint
            for kind,rgb in [('BlackFiber',dark),('HoneyFiber',honey),('FiberNormal',normal),('FiberRoughness',(rough,rough,rough))]:
                images[kind].extend(max(0,min(255,round(c))) for c in rgb)
    def chunk(name,data):
        return struct.pack('>I',len(data))+name+data+struct.pack('>I',zlib.crc32(name+data)&0xffffffff)
    texture_dir=OUT.parent/'Tack'
    texture_dir.mkdir(exist_ok=True)
    for name,pixels in images.items():
        stream=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',width,height,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(pixels,8))+chunk(b'IEND',b'')
        (texture_dir/(name+'.png')).write_bytes(stream)


def main():
    OUT.mkdir(parents=True,exist_ok=True)
    for mesh in (rose_mask(),cuff(),quiff(False),quiff(True),handlebars(),fairing()):
        triangles=sum(len(face)-3 for face in mesh.faces)
        path=OUT/(mesh.name+'.json')
        path.write_text(json.dumps({'materials':mesh.slots,'faces':mesh.faces},separators=(',',':')),encoding='utf8')
        print(f'{mesh.name}: {triangles} triangles, {len(mesh.slots)} material slots')
    mane_images()


if __name__=='__main__':
    main()
