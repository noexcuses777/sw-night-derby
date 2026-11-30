"""Fit skinned eye domes and leather cheekpieces to the editable RigLab horse and export Horse.fbx."""
import bpy, json, math, struct, sys, zlib
import numpy as np
from pathlib import Path
from mathutils import Matrix, Vector
ROOT=Path(__file__).resolve().parents[1]
BASE=(Path(sys.argv[sys.argv.index('--')+1]).resolve()
      if '--' in sys.argv else ROOT/'ArtSource/RigLab')
OUT=BASE/'Textures'
bpy.ops.wm.open_mainfile(filepath=str(BASE/'RigLab.blend'))
bpy.context.preferences.filepaths.save_version=0
# Restore the two intact source strap meshes when updating an already fitted editable rig.
previous_eye=bpy.data.objects.get('RacehorseOcularDetail')
if previous_eye:
    previous_mesh=previous_eye.data
    bpy.data.objects.remove(previous_eye,do_unlink=True)
    bpy.data.meshes.remove(previous_mesh)
    for name in ['DerbyIris','DerbyLid']:
        previous_material=bpy.data.materials.get(name)
        if previous_material and previous_material.users==0:bpy.data.materials.remove(previous_material)
    for suffix in ['L','R']:
        strap=bpy.data.objects['Cheekpiece_'+suffix]
        fitted_mesh=strap.data
        strap.data=bpy.data.meshes[strap['source_mesh']]
        bpy.data.meshes.remove(fitted_mesh)
body=bpy.data.objects['Tessalian_horse']
rig=body.parent
scene=bpy.context.scene
body.data.calc_loop_triangles()
geo=body.data
vco=np.array([v.co[:] for v in geo.vertices]); vno=np.array([v.normal[:] for v in geo.vertices])
tri=np.array([t.vertices[:] for t in geo.loop_triangles])
uv=np.array([[geo.uv_layers.active.data[l].uv[:] for l in t.loops] for t in geo.loop_triangles])
uv[:,:,0]=uv[:,:,0]*512-.5
uv[:,:,1]=(1-uv[:,:,1])*256-.5
ax,ay=(uv[:,1]-uv[:,0]).T
bx,by=(uv[:,2]-uv[:,0]).T
det=ax*by-bx*ay
def on_cheek(px,py,side):
    dx,dy=px-uv[:,0,0],py-uv[:,0,1]
    with np.errstate(invalid='ignore',divide='ignore'):
        a=(dx*by-bx*dy)/det; b=(ax*dy-ay*dx)/det
    with np.errstate(invalid="ignore"):
        inside=(a>=-1e-7)&(b>=-1e-7)&(a+b<1.0000001)&(abs(det)>1e-9)
    for k in np.flatnonzero(inside):
        w=np.array([1-a[k]-b[k],a[k],b[k]])
        ids=tri[k]
        p=w@vco[ids]
        if p[1]*side<0:continue
        n=w@vno[ids]
        if n[1]*side<0:n=-n
        n/=np.linalg.norm(n)
        weights={}
        for i,sw in zip(ids,w):
            for v in geo.vertices[i].groups:
                key=body.vertex_groups[v.group].name
                weights[key]=weights.get(key,0)+v.weight*sw
        return p,n,weights
    raise ValueError((px,py,side))

def write_iris():
    u,v=np.meshgrid(np.arange(256)+.5,np.arange(256)+.5)
    x=(u-128)/128; y=(128-v)/128
    # Physical height/halfwidth ~.45; fibres radiate from the elliptical horizontal pupil.
    a=np.arctan2(y*.54,x); rad=np.sqrt(x*x+(y*.54)**2)
    q=np.sqrt((x/.69)**2+((y+.055)/.17)**2)
    fibre=(.18*np.sin(137*a+5*np.sin(11*a)+14*rad)
          +.18*np.sin(79*a-8*rad+3*np.cos(13*a))
          +.20*np.sin(41*a+9*rad+3*np.sin(5*a))
          +.16*np.sin(219*a+23*rad))
    ring=np.maximum(0,1-rad**1.4)
    exposure=np.clip(.51+.45*ring+.32*fibre,.17,1.28)
    exposure*=1-.20*np.clip(y+.22,0,1)
    iris=exposure[:,:,None]*np.array([73,48,33])[None,None,:]
    # Two irregular pigmented folds (corpora nigra) on the upper pupil margin.
    top=.094+.039*np.sin(31*x+.4)+.021*np.cos(73*x)
    crest=(((x+.095)/.46)**2+((y-top)/.093)**2)<1
    pupil=np.clip((q-.97)*17,0,1);pupil[crest]=0
    pigment=np.array([16,14,13],dtype=float)
    rgb=pigment+(iris-pigment)*pupil[:,:,None]
    # A dark gradual limbal border; highlights are produced by geometry and scene light.
    limbus=np.clip((np.sqrt(x*x+y*y)-.66)/.40,0,1)**1.8
    rgb=rgb*(1-.58*limbus[:,:,None])
    def chunk(tag,data):
        return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data)&0xffffffff)
    scan=b''.join(b'\0'+r.tobytes() for r in np.uint8(np.clip(rgb,0,255)))
    (OUT/'DerbyIris.png').write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',256,256,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(scan,9))+chunk(b'IEND',b''))
write_iris()
spec={'DerbyIris':dict(base='DerbyIris.png',rgb=[1,1,1],roughness=.155,metallic=0,mask=False),
      'DerbyLid':dict(rgb=[.033,.016,.012],roughness=.39,metallic=0,mask=False)}

mats=[]
for key,s in spec.items():
    mat=bpy.data.materials.new(key);mat.use_nodes=True
    bs=mat.node_tree.nodes.get('Principled BSDF')
    bs.inputs['Roughness'].default_value=s['roughness']
    bs.inputs['Base Color'].default_value=(*s['rgb'],1)
    if 'base' in s:
        im=mat.node_tree.nodes.new('ShaderNodeTexImage')
        im.image=bpy.data.images.load(str(OUT/s['base']),check_existing=True)
        im.image.filepath='//Textures/'+s['base']
        mat.node_tree.links.new(im.outputs['Color'],bs.inputs['Base Color'])
    mats.append(mat)
mats.append(geo.materials[0])
co=[]; data=[]; weights=[]; faces=[];slots=[];faceuv=[]; centers=[]
def vertex(px,py,h,s,irisuv):
    p,n,w=on_cheek(px,py,s)
    co.append(p+n*h)
    data.append((irisuv,((px+.5)/512,1-(py+.5)/256)))
    weights.append(w)
    return len(co)-1
def face(ind,slot,s):
    norm=np.cross(co[ind[1]]-co[ind[0]],co[ind[2]]-co[ind[0]])
    if norm[1]*s<0:ind=ind[::-1]
    faces.append(ind);slots.append(slot)
    faceuv.append([data[i][1 if slot==2 else 0] for i in ind])
N=32
for s in [-1,1]:
    center=vertex(48.2,63.2,.0051,s,(.5,.5));centers.append(center)
    old=[]
    for ri,(r,h,slot) in enumerate([(.24,.00485,0),(.51,.00405,0),(.74,.00298,0),(.90,.00190,0),(1.0,.00115,0),(1.075,.00290,1),(1.115,.00244,1),(1.20,.00028,2)]):
        ring=[]
        for i in range(N):
            ang=i*math.tau/N;cs=math.cos(ang);sn=math.sin(ang)
            # Anatomical canthi taper faster than a regular ellipse.
            y=sn*(.67+.33*abs(sn))*(1.04 if sn>0 else .93)
            x=r*cs;z=r*y
            px=48.2+5.42*x
            py=63.2-.48*x-2.52*z
            offset=h
            if slot==1:offset*=.87+.17*max(sn,0)
            ring.append(vertex(px,py,offset,s,(.5-.496*x,.5+.496*z)))
        for i in range(N):
            j=(i+1)%N
            if not old:face([center,ring[i],ring[j]],slot,s)
            else:face([old[i],ring[i],ring[j],old[j]],slot,s)
        old=ring
me=bpy.data.meshes.new('RacehorseOcularDetail')
me.from_pydata(co,[],faces);me.update()
for mat in mats: me.materials.append(mat)
layer=me.uv_layers.new(name='UVMap')
for poly,slot,coords in zip(me.polygons,slots,faceuv):
    poly.material_index=slot;poly.use_smooth=True
    for li,tex in zip(poly.loop_indices,coords):layer.data[li].uv=tex
eye=bpy.data.objects.new(me.name,me);scene.collection.objects.link(eye);eye.parent=rig
for key in sorted({k for dic in weights for k in dic}):
    g=eye.vertex_groups.new(name=key)
    for i,d in enumerate(weights):
        if d.get(key,0)>1e-10:g.add([i],float(d[key]),'REPLACE')
mod=eye.modifiers.new('Source facial weights','ARMATURE');mod.object=rig
# Preserve the existing bit and crown attachment points when refitting the cheekpieces.
from mathutils.bvhtree import BVHTree
bind_surface=BVHTree.FromPolygons(vco.tolist(),tri.tolist(),all_triangles=True)
strap_original={}
strap_fitted={}
for suffix,side in [('R',-1),('L',1)]:
    strap=bpy.data.objects['Cheekpiece_'+suffix]
    strap.data.use_fake_user=True
    strap['source_mesh']=strap.data.name
    strap_original[strap.name]=strap.data
    original=np.array([v.co[:] for v in strap.data.vertices]).reshape(-1,8,3).mean(axis=1)
    # Hand-drawn (x,z) route from the old fittings, staying behind the orbital margin.
    path=[(original[0,0],original[0,2]),(1.430,1.794),(1.390,1.816),(1.353,1.841),
          (1.318,1.870),(1.285,1.901),(1.260,1.936),(1.239,1.969),
          (1.217,2.004),(1.197,2.037),(1.184,2.057),(original[-1,0],original[-1,2])]
    # Faces near the orbit bend quite sharply. Subdivide the guide and inherit the
    # cheek's local skin weights so the leather does not disappear into a turning head.
    path=[(a[0]+(b[0]-a[0])*j/4,a[1]+(b[1]-a[1])*j/4)
          for a,b in zip(path[:-1],path[1:]) for j in range(4)]+[path[-1]]
    rr=[];normals=[];skin_weights=[]
    for row,(x,z) in enumerate(path):
        origin=Vector((x,side*.33,z));d=Vector((0,-side,0))
        hit,n,index,_=bind_surface.ray_cast(origin,d,.50)
        if hit is None or n.y*side<.08:
            raise ValueError(('bridle missed head',suffix,row,tuple(origin)))
        ids=tri[index]; A,B,C=vco[ids]
        bc=np.linalg.lstsq(np.column_stack((B-A,C-A)),np.array(hit)-A,rcond=None)[0]
        bary=np.array([1-bc.sum(),*bc]).clip(0,1);bary/=bary.sum()
        n=Vector(bary@vno[ids]).normalized()
        if n.y*side<0:n.negate()
        sw={}
        for i,w in zip(ids,bary):
            for g in geo.vertices[i].groups:
                key=body.vertex_groups[g.group].name;sw[key]=sw.get(key,0)+w*g.weight
        if row in (0,len(path)-1):
            p=Vector(original[0 if row==0 else -1]);sw={'Horse_Head':1.}
        else:p=hit+n*.0056
        rr.append(p);normals.append(n);skin_weights.append(sw)
    verts_strap=[];polys=[]
    shape=[(-.006,-.0016),(-.0072,-.0007),(-.0072,.0006),(-.006,.0016),
           (.006,.0016),(.0072,.0006),(.0072,-.0007),(.006,-.0016)]
    for row,p in enumerate(rr):
        tangent=(rr[min(row+1,len(rr)-1)]-rr[max(row-1,0)]).normalized()
        wide=tangent.cross(normals[row]).normalized();n=wide.cross(tangent).normalized()
        for w,h in shape:verts_strap.append(p+wide*w+n*h)
        if row:
            for j in range(8):
                k=(j+1)%8;poly=[8*(row-1)+j,8*row+j,8*row+k,8*(row-1)+k]
                # Each bevel face points away from the strap's centerline.
                face_normal=(verts_strap[poly[1]]-verts_strap[poly[0]]).cross(verts_strap[poly[2]]-verts_strap[poly[0]])
                offset=verts_strap[poly[1]].lerp(verts_strap[poly[2]],.5)-p
                if face_normal.dot(offset)<0:poly.reverse()
                polys.append(poly)
    me_strap=bpy.data.meshes.new(strap.name+'_FlatLeather')
    me_strap.from_pydata(verts_strap,[],polys);me_strap.materials.append(strap.data.materials[0]);me_strap.update()
    for p in me_strap.polygons:p.use_smooth=True
    strap.data=me_strap;strap_fitted[strap.name]=me_strap
    for row,sw in enumerate(skin_weights):
        for key,w in sw.items():
            if w<=1e-6:continue
            group=strap.vertex_groups.get(key) or strap.vertex_groups.new(name=key)
            group.add(list(range(8*row,8*row+8)),float(w),'REPLACE')


a=rig.animation_data.action
bpy.ops.object.select_all(action='DESELECT')
bpy.context.view_layer.objects.active=rig
rig.select_set(True);rig.animation_data.action=None
for b in rig.pose.bones:b.matrix_basis=Matrix.Identity(4)
for o in rig.children:
    if o.type=='MESH':o.select_set(True)
scene.frame_start=0;scene.frame_end=1;scene.frame_set(0)
bpy.ops.export_scene.fbx(filepath=str(BASE/'Horse.fbx'),use_selection=True,
            axis_forward='-Y',axis_up='Z',apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',
            add_leaf_bones=False,bake_anim=False,bake_anim_use_all_actions=False,
            bake_anim_use_nla_strips=False,bake_anim_step=.5,bake_anim_simplify_factor=0,path_mode='RELATIVE')
rig.animation_data.action=a
scene.frame_end=14;scene.frame_set(0)
bpy.ops.object.select_all(action='DESELECT')
bpy.context.view_layer.objects.active=rig
bpy.ops.wm.save_as_mainfile(filepath=str(BASE/'RigLab.blend'))
specfile=BASE/'materials.json'
materials=json.loads(specfile.read_text(encoding='utf-8-sig'))
materials.update(spec)
pending=specfile.with_name('materials.ocular.tmp')
pending.write_text(json.dumps(materials,indent=2)+'\n',encoding='utf-8')
pending.replace(specfile)
print('SW Night Derby: fitted original-UV eyes and bridle saved with 71-bone source rig.',flush=True)
