"""Seated mid-distance grandstand figures. Local +Y is towards the track."""
from math import cos, pi, sin, sqrt
from random import Random


def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def scale(a, k):
    return tuple(x * k for x in a)


def normal(a):
    return scale(a, 1 / sqrt(dot(a, a)))


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def fabric(mesh, material, rings):
    """Join indexed, changing outlines. Each section is open until capped by its neighbour."""
    count = len(rings[0])
    for a, b in zip(rings, rings[1:]):
        for i in range(count):
            j = (i + 1) % count
            mesh.face(material, [a[i], a[j], b[j], b[i]])
    for ring in (rings[0][::-1], rings[-1]):
        center = tuple(sum(v[i] for v in ring)/count for i in range(3))
        for i in range(count):
            mesh.face(material, [center, ring[i], ring[(i+1) % count]])


def loft(mesh, material, profiles, sides=10, contour=None):
    rings = []
    for level, (x, y, z, rx, ry) in enumerate(profiles):
        ring = []
        for i in range(sides):
            a = i*2*pi/sides
            p = (x + rx*cos(a), y + ry*sin(a), z)
            ring.append(contour(p, level, a) if contour else p)
        rings.append(ring)
    fabric(mesh, material, rings)


def limb(mesh, material, sections, sides=7):
    rings = []
    for i, (x,y,z,width,depth) in enumerate(sections):
        center = (x,y,z)
        lower = sections[max(0,i-1)][:3]
        upper = sections[min(len(sections)-1,i+1)][:3]
        axis = normal(sub(upper,lower))
        across = (1,0,0) if abs(axis[0]) < .86 else (0,1,0)
        u = normal(sub(across, scale(axis,dot(across,axis))))
        v = cross(axis,u)
        rings.append([add(center,add(scale(u,width*cos(k*2*pi/sides)),scale(v,depth*sin(k*2*pi/sides)))) for k in range(sides)])
    fabric(mesh, material, rings)


def person(Mesh, index, top, skin, trouser, hair):
    mesh = Mesh("Gallery%02d" % (index+1))
    gesture = index % 4
    width = [.97,1.07,.92,1.02][(index//2) % 4]
    lean = [.06,.025,.082,.045][gesture]
    # Seated hip, lumbar curve, waist, lower ribcage, collar and sloped shoulder.
    loft(mesh, top, [
        (0,-.054,.257,.145*width,.117), (0,-.039,.309,.175*width,.128),
        (0,-.035,.415,.162*width,.112), (0,-.023,.50,.141*width,.103),
        (0,lean-.031,.64,.171*width,.117), (0,lean-.012,.733,.198*width,.111),
        (0,lean,.764,.193*width,.090), (0,lean+.003,.802,.094,.070)
    ], 10, lambda p,n,a:(p[0],p[1],p[2]-.047*abs(cos(a)) if n==6 else p[2]))
    neck_y = lean+.015
    loft(mesh, skin, [(0,neck_y,.785,.061,.056),(0,neck_y,.850,.047,.049),
                      (0,neck_y+.005,.878,.054,.055)], 8)
    # One head surface carries the occiput, jaw, chin, brow, eye sockets and brow-facing nasal ridge.
    head_y = neck_y+.008
    def face_point(p, row, angle):
        front=max(sin(angle),0)**8
        depth={0:.024,1:.022,2:.016,3:.044,4:-.004,5:.015}.get(row,0)
        return (p[0],p[1]+front*depth,p[2])
    loft(mesh, skin, [(0,head_y+.011,.848,.042,.048), (0,head_y+.010,.866,.068,.065),
        (0,head_y+.005,.889,.079,.078), (0,head_y,.924,.081,.077),
        (0,head_y-.004,.945,.087,.083),(0,head_y-.010,.963,.089,.085),
        (0,head_y-.013,1.006,.084,.079),(0,head_y-.014,1.038,.057,.059)],12,face_point)
    def hairline(p,row,a):
        # Sides sweep below the temples; short and nape-length cuts vary by figure.
        return (p[0],p[1],p[2]-(1-sin(a))*(.027+.014*(index%3)) if row==0 else p[2])
    loft(mesh,hair,[(0,head_y-.009,.980,.092,.089),(0,head_y-.014,1.008,.089,.085),
        (0,head_y-.019,1.038,.067,.069),(0,head_y-.021,1.052,.029,.032)],12,hairline)
    if index%3==1:
        loft(mesh,top,[(0,head_y-.012,.979,.094,.092),(0,head_y-.013,1.007,.095,.093),
            (0,head_y-.016,1.041,.071,.063),(0,head_y-.017,1.049,.041,.043)],10)
        # Curved baseball cap peak; top, underside and bound front seam.
        lo=[];hi=[]
        for k in range(7):
            f=(k-3)/3
            lo.append((f*.079,head_y+.036+.038*(1-f*f),.985-.013*f*f))
            hi.append((f*.079,head_y+.070+.077*(1-f*f),.976-.015*f*f))
        for k in range(6):
            mesh.face(top,[lo[k],hi[k],hi[k+1],lo[k+1]][::-1])
            mesh.face(top,[(x,y,z-.0035) for x,y,z in [lo[k],hi[k],hi[k+1],lo[k+1]]])
    elif index%4==0:
        # Lapels make the blazer readable from the front even in a long lens.
        for sign in (-1,1):
            mesh.face("Canvas",[(sign*.085,lean+.042,.79),(sign*.026,lean+.101,.689),
                (sign*.091,lean+.092,.722)],[(0,0),(1,1),(1,0)])
    for sign in (-1,1):
        hip=(sign*.091,-.045,.325)
        knee=(sign*(.125 if gesture!=1 else .107),.315-.015*sign,.366+.013*sign)
        ankle=(sign*(.133 if gesture!=2 else .101),.185+.022*sign,.077)
        thigh_mid=add(scale(hip,.55),scale(knee,.45));calf=add(scale(knee,.46),scale(ankle,.54))
        limb(mesh,trouser,[(*hip,.09,.089),(*thigh_mid,.083,.082),(*knee,.066,.063),
            (*calf,.064,.055),(*ankle,.044,.043)])
        x,y,z=ankle
        # Raised heel counter, roomier vamp and a flattened forefoot share an outsole.
        loft(mesh,"GalleryShoe",[(x,y+.052,.006,.050,.123),(x,y+.052,.024,.052,.124),
            (x,y+.052,.048,.051,.110),(x,y+.013,.078,.046,.061),(x,y-.012,.102,.043,.046)],8)
        shoulder=(sign*.178*width,lean-.006,.737)
        if gesture==0 and sign==1:  # A wave stays within one seat's sight line.
            elbow=(.228,.092,.846); wrist=(.245,.136,1.018); palm=(.235,.148,1.091)
        elif gesture==1:  # Both hands keep a folded race card open.
            elbow=(sign*.187,.068,.551); wrist=(sign*.082,.249,.579); palm=(sign*.082,.278,.585)
        elif gesture==2 and sign==-1:  # Forearm and index finger projected towards the track.
            elbow=(-.177,.227,.632);wrist=(-.117,.398,.723);palm=(-.105,.449,.747)
        else:  # Triceps to elbow to wrist draped across the upper leg.
            elbow=(sign*.191,.106,.523);wrist=(sign*.127,.232,.416);palm=(sign*.117,.280,.397)
        cuff=add(scale(elbow,.36),scale(wrist,.64))
        limb(mesh,top,[(*shoulder,.065,.061),(*elbow,.048,.047),(*cuff,.040,.038)])
        limb(mesh,skin,[(*cuff,.034,.034),(*wrist,.027,.024),(*palm,.030,.018)])
        if gesture==2 and sign==-1:
            limb(mesh,skin,[(*palm,.013,.012),(-.102,.502,.770,.009,.008),(-.101,.520,.773,.005,.005)],5)
    if gesture==1:
        fold=(0,.28,.619)
        for sign in (-1,1):
            pts=[(0,.31,.558),(sign*.111,.287,.552),(sign*.111,.234,.646),fold]
            mesh.face("Ivory",pts);mesh.face("Ivory",[(x,y-.002,z) for x,y,z in reversed(pts)])
    mesh.save()
    return mesh.name


def add_gallery(Mesh, place, materials):
    palettes = {
        "GalleryOchre":(.39,.19,.052,.80),"GalleryBlue":(.049,.113,.252,.82),
        "GalleryWine":(.241,.046,.057,.87),"GalleryBone":(.53,.48,.35,.88),
        "GallerySage":(.142,.229,.166,.86),"GallerySlate":(.108,.138,.173,.89),
        "GalleryDenim":(.045,.070,.102,.91),"GalleryBrown":(.151,.099,.064,.89),
        "GallerySkinA":(.55,.309,.206,.64),"GallerySkinB":(.315,.151,.090,.65),
        "GallerySkinC":(.151,.071,.041,.67),"GalleryHair":(.037,.024,.019,.80),
        "GallerySilver":(.270,.250,.217,.84),"GalleryShoe":(.038,.040,.035,.56)
    }
    materials.update({key:[*surface,0] for key,surface in palettes.items()})
    tops=["GalleryOchre","GalleryBlue","GalleryWine","GalleryBone","GallerySage","GallerySlate"]
    skins=["GallerySkinA","GallerySkinB","GallerySkinC"]
    variants=[]
    for i in range(12):
        variants.append(person(Mesh,i,tops[i%6],skins[(i+i//3)%3],
            "GalleryBrown" if i%3==0 else "GalleryDenim","GallerySilver" if i%5==0 else "GalleryHair"))
    rng=Random(190837)
    for bay in range(31):
        # Group occupancy varies along the stand, with the centre denser than the wings.
        fill=.42+.22*(1-abs(bay-15)/15)+rng.uniform(-.05,.05)
        for row in range(11):
            for seat in range(12):
                if rng.random()>fill:
                    continue
                x=(bay-15)*8-3.24+seat*.56+rng.uniform(-.012,.012)
                y=-25-row*.88
                z=.42+row*.42
                width=rng.uniform(.94,1.02)
                # Keep body scale in a narrow range so its hips stay on the moulded seat.
                place(rng.choice(variants),x,y,z,rng.uniform(-7,7),width,1,rng.uniform(.96,1.04))
