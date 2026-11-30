"""Blender 3.3 background bake, run with the RigLab.blend opened."""
import hashlib
import json
from pathlib import Path
import sys

import bpy
import numpy as np


OUT = Path(__file__).resolve().parent
RIG = Path(bpy.data.filepath).parent
TEX = RIG / "Textures"
W, H = 2048, 1024
body = bpy.data.objects["Tessalian_horse"]
mesh = body.data
mesh.calc_loop_triangles()
uvs = mesh.uv_layers.active.data
rig = bpy.data.objects["HorseRig"]
land = {b.name: np.array(b.head_local, dtype=float) for b in rig.data.bones}
rng = np.random.default_rng(81627)


def unit(v):
    return v / np.maximum(1.e-7, np.linalg.norm(v, axis=-1, keepdims=True))


def ramp(lo, hi, x):
    t = np.clip((x - lo)/(hi - lo), 0, 1)
    return t*t*(3-2*t)


def arr_image(path):
    img = bpy.data.images.load(str(path), check_existing=True)
    img.colorspace_settings.name = "Non-Color"
    w, h = img.size
    values = np.empty(w*h*4, np.float32)
    img.pixels.foreach_get(values)
    return values.reshape(h, w, 4)[:, :, :3]


def save_png(name, rgb):
    data = np.ones((H, W, 4), np.float32)
    data[:, :, :3] = rgb
    image = bpy.data.images.new(name, W, H, alpha=False, float_buffer=False)
    image.colorspace_settings.name = "Non-Color"
    image.pixels.foreach_set(data.ravel())
    image.file_format = "PNG"
    image.filepath_raw = str(OUT/name)
    image.save()
    bpy.data.images.remove(image)


def bilinear(src):
    h, w = src.shape[:2]
    x = (np.arange(W)+.5)*w/W-.5
    y = (np.arange(H)+.5)*h/H-.5
    ix, iy = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = (x-ix)[None, :, None], (y-iy)[:, None, None]
    a, b = np.clip(ix,0,w-1), np.clip(ix+1,0,w-1)
    c, d = np.clip(iy,0,h-1), np.clip(iy+1,0,h-1)
    row = src[:,a]*(1-fx)+src[:,b]*fx
    return (row[c]*(1-fy)+row[d]*fy).astype(np.float32)


def part(n):
    if n == "Horse_Head" or "ear" in n:
        return 0
    if "Neck" in n:
        return 1
    if any(k in n for k in ("Arm","Forearm","Hand","Hoof","Shin","Foot","Leg")):
        return 2
    return 3


target = {"Arm":"Forearm","Forearm":"Hand","Hand":"Hoof","Leg":"Shin","Shin":"Foot","Foot":"Hoof_back"}
verts = np.array([v.co[:] for v in mesh.vertices])
region = np.zeros((len(verts), 4))
leg = np.zeros((len(verts), 3))
for v in mesh.vertices:
    for g in v.groups:
        name = body.vertex_groups[g.group].name
        which = part(name)
        region[v.index, which] += g.weight
        if which == 2:
            base, side = name[6:].rsplit("_",1)
            child = "Horse_" + target.get(base,"") + "_" + side
            d = unit(land[child]-land[name]) if child in land else [0.,0.,-1.]
            leg[v.index] += g.weight*np.asarray(d)

tris = list(mesh.loop_triangles)
parent = list(range(len(tris)))


def root(i):
    while parent[i] != i:
        parent[i] = parent[parent[i]]
        i = parent[i]
    return i


# Match chart edges by UV, including the exactly mirrored body sides which
# intentionally share texture coordinates. Unrelated geometric islands remain separate.
edges = {}
tri_uv = []
for i, tr in enumerate(tris):
    uv = np.array([uvs[j].uv[:] for j in tr.loops])
    tri_uv.append(uv)
    key = [tuple(np.round(p*1000000).astype(int)) for p in uv]
    for a, b in [(0,1),(1,2),(2,0)]:
        if key[a] == key[b]:
            continue
        e = tuple(sorted([key[a],key[b]]))
        if e in edges:
            parent[root(i)] = root(edges[e])
        else:
            edges[e] = i
chart = np.full((H,W),-1,np.int32)
owner = np.full((H,W),-1,np.int32)
flow = np.zeros((H,W,2),np.float32)
length = np.zeros((H,W),np.float32)
rough = np.full((H,W),.82,np.float32)
amount = np.zeros((H,W),np.float32)
region_map = np.zeros((H,W),np.uint8)
conflict = np.zeros((H,W),bool)
fold_points = np.zeros((H,W,3),np.float32)
max_overlapping_delta = 0.
face_direction = unit(land["PhotoNose"]-land["Horse_Head"])


def field(pos, weights, leg_dir):
    x, y, z = pos.T
    side = np.tanh(y/.07)
    head, neck, limb = weights[:,:3].T
    hoof = limb*(1-ramp(.105,.20,z))
    toward_nose = (pos-land["Horse_Head"])@face_direction
    muzzle = head*ramp(.255,.45,toward_nose)
    shoulder = np.exp(-((x-land["Horse_Neck"][0])/.33)**2-((z-1.17)/.51)**2)
    haunch = np.exp(-((x-land["Horse_Femur_L"][0])/.33)**2)
    underside = (1-ramp(.94,1.22,z))*weights[:,3]
    # A slight reversal under the flank follows the local stifle whorl;
    # the oblique shoulder and round hindquarter otherwise stream distally.
    flank_volute = np.exp(-((x+.28)/.16)**2-((z-1.08)/.14)**2)
    trunk = unit(np.column_stack((-.96+.47*haunch+.98*flank_volute,
        .18*side, -.23-.59*shoulder-.91*haunch+.89*flank_volute)))
    poll_to_withers = unit(land["Horse_Neck"] - land["Horse_Neck_2"])
    neckdir = np.tile(poll_to_withers,(len(x),1))
    neckdir[:,1] += .27*side
    neckdir[:,2] -= .17
    hd = np.tile(face_direction,(len(x),1))
    hd[:,1] += .12*side
    flow3 = (weights[:,3,None]*trunk + neck[:,None]*unit(neckdir) +
             head[:,None]*unit(hd) + leg_dir)
    r = (.70-.058*shoulder-.030*haunch+.065*underside)*weights[:,3]
    r += .63*neck + .655*head + .71*limb - .16*muzzle - .18*hoof
    l = .022*weights[:,3] + .017*neck + .012*head + .014*limb
    return unit(flow3),np.clip(r,.46,.81), l, (1-.97*muzzle)*(1-hoof), np.argmax(weights,axis=1)


for i,tr in enumerate(tris):
    uv = tri_uv[i] * [W,H]-.5
    v = np.array(tr.vertices)
    pv = verts[v]
    a,b,c = uv
    corners = np.stack((b-a,c-a),axis=1)
    if abs(np.linalg.det(corners)) < 1.e-6:
        continue
    low = np.maximum(np.ceil(uv.min(axis=0)).astype(int),0)
    high = np.minimum(np.floor(uv.max(axis=0)).astype(int),[W-1,H-1])
    if np.any(high<low):
        continue
    inv = np.linalg.inv(corners)
    yy,xx = np.mgrid[low[1]:high[1]+1,low[0]:high[0]+1]
    ab = (np.stack((xx-a[0],yy-a[1]),axis=-1)@inv.T).reshape(-1,2)
    w = np.column_stack((1-ab.sum(axis=1), ab))
    ok = np.all(w >= -1.e-6,axis=1)
    xx,yy,w = xx.ravel()[ok],yy.ravel()[ok],w[ok]
    if not len(xx):
        continue
    pos = w@pv
    abs_pos = pos.copy()
    abs_pos[:,1] = np.abs(pos[:,1])
    was = owner[yy,xx]>=0
    if np.any(was):
        separation = np.linalg.norm(fold_points[yy[was],xx[was]]-abs_pos[was],axis=1)
        max_overlapping_delta = max(max_overlapping_delta,float(separation.max()))
        conflict[yy[was],xx[was]] |= separation>.045
    # Stable representative for bilaterally coincident charts.
    keep = ~was
    xx,yy,w,pos,abs_pos = xx[keep],yy[keep],w[keep],pos[keep],abs_pos[keep]
    if not len(xx):
        continue
    surface_dir,r,span,strength,group = field(pos,w@region[v],w@leg[v])
    dp = np.stack((pv[1]-pv[0],pv[2]-pv[0]),axis=1)@inv
    duv = surface_dir @ np.linalg.pinv(dp).T
    projected = np.linalg.norm(duv@dp.T,axis=1)
    density = np.linalg.norm(duv,axis=1)
    flow[yy,xx] = unit(duv)
    length[yy,xx] = np.clip(span*density,4.4,26)
    rough[yy,xx] = r
    amount[yy,xx] = strength*ramp(.06,.42,projected)
    region_map[yy,xx] = group
    fold_points[yy,xx] = abs_pos
    chart[yy,xx] = root(i)
    owner[yy,xx] = i


# Small islands and unrelated overlapping skin cannot carry resolved fibres.
# Leave the current normal and 0.82 roughness on those surfaces. The existing
# painted eye has its own material study, so reserve its shared atlas ellipse.
valid = chart>=0
ids,areas = np.unique(chart[valid], return_counts=True)
small = np.isin(chart,ids[areas<1600])
grid_y,grid_x = np.ogrid[:H,:W]
source_u = (grid_x+.5)*512/W-.5
source_top = 255.5-(grid_y+.5)*256/H
eye_dist = np.sqrt(((source_u-48.4)/6.1)**2+((source_top-63.1)/3.1)**2)
eye_protect = ramp(1.,1.42,eye_dist)
safe = valid & ~small & ~conflict
amount *= safe*eye_protect
rough = .82+(rough-.82)*safe*eye_protect


def inside_chart(a):
    p = np.pad(a,1,constant_values=-2)
    return ((a==p[1:-1,:-2])&(a==p[1:-1,2:])&(a==p[:-2,1:-1])&(a==p[2:,1:-1]))


def erode(mask):
    p = np.pad(mask,1,constant_values=False)
    return p[1:-1,:-2]&p[1:-1,2:]&p[:-2,1:-1]&p[2:,1:-1]&mask


inner = safe & inside_chart(chart)
# Geometric seams can run between UVs on the same connected chart. Taper
# explicitly on *both* sides, and continue the tiny nose-interior island's
# baseline roughness for a few texels across its adjoining muzzle edge.
physical = {}
for i,tr in enumerate(tris):
    xyz = [tuple(np.round(verts[j],4)) for j in tr.vertices]
    for a,b in [(0,1),(1,2),(2,0)]:
        if xyz[a]==xyz[b]:
            continue
        if xyz[a]>xyz[b]:
            a,b=b,a
        physical.setdefault((xyz[a],xyz[b]),[]).append((i,tri_uv[i][a],tri_uv[i][b]))
small_ids = set(ids[areas<1600])
fallback_edge = np.zeros_like(safe)
for sides in physical.values():
    if len(sides)!=2:
        continue
    if max(np.linalg.norm((sides[0][j]-sides[1][j])*[W,H]) for j in (1,2))<8:
        continue
    use_fallback = any(root(i) in small_ids for i,_,_ in sides)
    for i,p,q in sides:
        delta = (q-p)*[W,H]
        qpix = np.linspace(p*[W,H]-.5,q*[W,H]-.5,2+int(np.linalg.norm(delta)*2))
        xy = np.clip(np.rint(qpix).astype(int),0,[W-1,H-1])
        inner[xy[:,1],xy[:,0]] = False
        if use_fallback:
            fallback_edge[xy[:,1],xy[:,0]] = True
if fallback_edge.any():
    border_dist = np.zeros((H,W),np.float32)
    outside = ~fallback_edge
    for _ in range(16):
        border_dist += outside/16.
        # Pad with true at the image boundary for this interior distance field.
        p = np.pad(outside,1,constant_values=True)
        outside &= p[1:-1,:-2]&p[1:-1,2:]&p[:-2,1:-1]&p[2:,1:-1]
    rough = .82+(rough-.82)*ramp(.18,1,border_dist)
edge_weight = np.zeros((H,W),np.float32)
for _ in range(10):
    edge_weight += inner*.1
    inner = erode(inner)
amount *= edge_weight

# Seed individually tapered, slightly curved, overlapping hair bundles. Their
# lengths are in metres then projected into this triangle's texel basis.
# Minimum filtered width avoids single-texel glitter on the compressed normal.
sy,sx = np.mgrid[2:H-2:5,2:W-2:5]
sx = sx.ravel()+rng.integers(-2,3,sx.size)
sy = sy.ravel()+rng.integers(-2,3,sy.size)
eligible = amount[sy,sx]>.035
sx,sy = sx[eligible],sy[eligible]
g = flow[sy,sx]
theta = np.arctan2(g[:,1],g[:,0]) + rng.normal(0,.10,len(sx))
dx,dy = np.cos(theta),np.sin(theta)
span = length[sy,sx]*rng.uniform(.70,1.22,len(sx))
wid = np.clip(.085*span,.90,1.65)*rng.uniform(.90,1.20,len(sx))
sign = rng.uniform(.62,1.15,len(sx))
curvature = rng.uniform(-.85,.85,len(sx))
height = np.zeros((H,W),np.float32)
for oy in range(-18,19):
    for ox in range(-18,19):
        cyl = 2*(ox*dx+oy*dy)/span
        along = np.maximum(0,1-cyl*cyl)
        cross = (-ox*dy+oy*dx-curvature*along)/np.maximum(.58,wid*(.25+.75*np.sqrt(along)))
        use = (along>0)&(np.abs(cross)<1.8)
        if not np.any(use):
            continue
        xx,yy = sx[use]+ox,sy[use]+oy
        ok = (xx>=0)&(xx<W)&(yy>=0)&(yy<H)
        indices = np.flatnonzero(use)[ok]
        xx,yy = xx[ok],yy[ok]
        same = chart[yy,xx]==chart[sy[indices],sx[indices]]
        indices,xx,yy = indices[same],xx[same],yy[same]
        # Normalised Gaussian ridge with smoothly falling tips, measured in texels.
        np.add.at(height,(yy,xx),sign[indices]*along[indices]**.80*np.exp(-1.9*cross[indices]**2))

raw_macro = bilinear(arr_image(TEX/"horse_norm.png"))*2-1
macro = unit(raw_macro)
gy,gx = np.gradient(height)
active = amount>.35
parallel = gx*flow[:,:,0]+gy*flow[:,:,1]
crosswise = -gx*flow[:,:,1]+gy*flow[:,:,0]
alignment_rms = float(np.sqrt(np.mean(crosswise[active]**2)/np.mean(parallel[active]**2)))
detail = unit(np.stack((-gx*amount*.235,-gy*amount*.235,np.ones_like(height)),axis=-1))
t = macro.copy()
t[:,:,2] += 1.
u = detail*np.array([-1.,-1.,1.],np.float32)
final = unit(t * (np.sum(t*u,axis=-1, keepdims=True)/np.maximum(t[:,:,2:],1.e-5)) - u)
rough = np.clip(rough+.015*amount*np.tanh(height-.35),0,1)

# Extend only roughness over unused atlas texels so bilinear sampling at UV
# seams does not sample artificial black. The original macro already has padding.
fill = valid.copy()
for _ in range(18):
    old = fill.copy()
    for dy,dx in ((-1,0),(1,0),(0,-1),(0,1)):
        neighbor = np.roll(old,(dy,dx),(0,1))
        if dy < 0: neighbor[-1] = False
        if dy > 0: neighbor[0] = False
        if dx < 0: neighbor[:,-1] = False
        if dx > 0: neighbor[:,0] = False
        take = neighbor & ~fill
        rough[take] = np.roll(rough,(dy,dx),(0,1))[take]
        fill |= take

# Preserve the original normal's vector length at sharp painted transitions;
# this keeps mip interpolation close to the original macro at seams.
relief = np.linalg.norm(raw_macro,axis=-1,keepdims=True)*final
if "--measure-only" not in sys.argv:
    save_png("CoatMicroNormal_GL.png",np.clip(relief*.5+.5,0,1))
    save_png("CoatMicroRoughness.png",rough[:,:,None])
hashes = {p.name:hashlib.sha256(p.read_bytes()).hexdigest()
          for p in sorted(TEX.glob("horse_*.png")) if p.name!="horse_norm.png"}
measured = {}
for mip in range(6):
    dot = np.clip(np.sum(unit(final)*unit(macro),axis=-1),-1,1)
    angle = np.degrees(np.arccos(dot))
    mask = (amount>.35)
    measured[str(mip)] = {str(q):round(float(np.percentile(angle[mask],q)),3) for q in (50,90,99)}
    def down(a):
        return .25*(a[0::2,0::2]+a[1::2,0::2]+a[0::2,1::2]+a[1::2,1::2])
    final,macro,amount = down(final),down(macro),down(amount)
saved = arr_image(OUT/"CoatMicroRoughness.png")[:,:,0]
summary = dict(mesh=body.name,triangles=len(tris),total_uv_charts=len(ids),chart_sizes_desc=sorted(map(int,areas),reverse=True),
    covered_texels=int(valid.sum()), conflict_texels=int(conflict.sum()),small_chart_texels=int(small.sum()),
    unrelated_overlap_max_m=round(max_overlapping_delta,5),directional_bundles=len(sx),
    crosswise_to_lengthwise_height_slope_rms=round(alignment_rms,4),
    reserve_eye_source_texels=[48.4,63.1,6.1,3.1], original_coat_sha256=hashes,
    filtered_normal_change_deg_median_p90_p99=measured,
    roughness_by_group_p10_p50_p90={n:np.percentile(saved[(region_map==i)&safe],[10,50,90]).round(3).tolist()
                for i,n in enumerate(("head","neck","legs","trunk"))},
    roughness_reserve_max_error=float(np.abs(saved[(eye_dist<1)&valid]-.82).max()),
    exported_roughness_mean_abs_quantisation=float(np.abs(saved-rough).mean()))
(OUT/"bake_measurements.json").write_text(json.dumps(summary,indent=2),encoding="utf8")
print("BAKED",summary,flush=True)
