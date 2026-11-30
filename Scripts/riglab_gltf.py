"""Read and sample the uncompressed glTF 2.0 source used by the rig lab."""
import json
import struct
from pathlib import Path
from xml.etree import ElementTree

import numpy as np


def trs(t, r, s):
    x, y, z, w = r
    mat = np.eye(4)
    mat[:3,:3] = np.array([
        [1-2*(y*y+z*z), 2*(x*y-w*z), 2*(x*z+w*y)],
        [2*(x*y+w*z), 1-2*(x*x+z*z), 2*(y*z-w*x)],
        [2*(x*z-w*y), 2*(y*z+w*x), 1-2*(x*x+y*y)]]) @ np.diag(s)
    mat[:3,3] = t
    return mat


class Scene:
    def __init__(self, path):
        data = Path(path).read_bytes()
        assert data[:4] == b'glTF'
        size = struct.unpack_from('<I', data, 12)[0]
        self.doc = json.loads(data[20:20+size])
        self.bin = memoryview(data)[28+size:]
        self.nodes = self.doc['nodes']
        self.parents = {j:i for i,n in enumerate(self.nodes) for j in n.get('children',[])}
        self.values = {}
        self.clips = {}
        for a in self.doc['animations']:
            if a['name'] not in ('run', 'idle'):
                continue
            channels = []
            for c in a['channels']:
                s = a['samplers'][c['sampler']]
                channels.append((c['target']['node'], c['target']['path'],
                                 self.access(s['input']).ravel(), self.access(s['output']),
                                 s.get('interpolation','LINEAR')))
            self.clips[a['name']] = channels

    def access(self, index):
        if index not in self.values:
            a=self.doc['accessors'][index]
            b=self.doc['bufferViews'][a['bufferView']]
            dtype=np.dtype({5120:'i1',5121:'u1',5122:'<i2',5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']])
            width={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16}[a['type']]
            offset=a.get('byteOffset',0)+b.get('byteOffset',0)
            self.values[index]=np.ndarray((a['count'],width),dtype=dtype,buffer=self.bin,
                    offset=offset,strides=(b.get('byteStride',dtype.itemsize*width),dtype.itemsize))
        return self.values[index]

    def duration(self, clip):
        return max(float(times[-1]) for _,_,times,_,_ in self.clips[clip])

    def world(self, clip, t):
        local = [{k:n.get(k,v) for k,v in (('translation',[0,0,0]),('rotation',[0,0,0,1]),
                  ('scale',[1,1,1]))} for n in self.nodes]
        for node,path,times,values,interpolation in self.clips.get(clip, []):
            right = np.searchsorted(times,t,side='right')
            left = max(0,right-1)
            if right == 0 or right == len(times) or interpolation == 'STEP':
                val = values[left]
            else:
                weight=(t-times[left])/(times[right]-times[left])
                a=values[left]
                b=values[right]
                if path=='rotation':
                    dot=np.dot(a,b)
                    if dot<0:
                        b=-b
                        dot=-dot
                    if dot<0.9995:
                        angle=np.arccos(np.clip(dot,-1,1))
                        val=(a*np.sin((1-weight)*angle)+b*np.sin(weight*angle))/np.sin(angle)
                    else:
                        val=a+(b-a)*weight
                    val=val/np.linalg.norm(val)
                else:
                    val=a+(b-a)*weight
            local[node][path]=val
        out=[None]*len(self.nodes)
        def resolve(i):
            if out[i] is None:
                n=self.nodes[i]
                m=(np.asarray(n['matrix']).reshape((4,4)).T if 'matrix' in n
                   else trs(local[i]['translation'],local[i]['rotation'],local[i]['scale']))
                out[i]=resolve(self.parents[i])@m if i in self.parents else m
            return out[i]
        for i in range(len(out)):
            resolve(i)
        return np.asarray(out)

    def posed(self, node, world):
        obj=self.nodes[node]
        prim=self.doc['meshes'][obj['mesh']]['primitives'][0]
        attr=prim['attributes']
        p=self.access(attr['POSITION'])
        v=np.c_[p,np.ones(len(p))]
        if 'skin' not in obj:
            return (world[node]@v.T).T[:,:3]
        skin=self.doc['skins'][obj['skin']]
        ibm=self.access(skin['inverseBindMatrices']).reshape((-1,4,4)).transpose((0,2,1))
        mats=world[skin['joints']]@ibm
        joint=self.access(attr['JOINTS_0'])
        weight=self.access(attr['WEIGHTS_0'])
        posed=np.einsum('nkij,nj->nki',mats[joint],v)
        return np.einsum('nki,nk->ni',posed,weight)[:,:3]


class NativeRun:
    """Recover the original 60 Hz horse stride lost in the lower-rate assembled GLB clip."""
    def __init__(self, scene, dae):
        from mathutils import Matrix
        self.scene=scene
        ns={'c':'http://www.collada.org/2005/11/COLLADASchema'}
        tree=ElementTree.parse(dae)
        nodes={v.get('id'):v for v in tree.findall('.//c:visual_scene//c:node',ns)}
        parents={ch.get('id'):k for k,v in nodes.items() for ch in v.findall('c:node',ns)}
        rest={k:np.fromstring(v.findtext('c:matrix','',ns),sep=' ').reshape(4,4) for k,v in nodes.items()}
        tracks={}
        for a in tree.findall('.//c:animation',ns):
            ch=a.find('c:channel',ns)
            if ch is None:continue
            output=next(v for v in a.findall('c:source',ns) if v.get('id').endswith('output'))
            tracks[ch.get('target').split('/')[0]]=np.fromstring(output.findtext('c:float_array','',ns),sep=' ').reshape(-1,4,4)
        def pose(frame):
            world={}
            for k in nodes:
                m=rest[k] if frame is None or k not in tracks else tracks[k][frame]
                world[k]=world[parents[k]]@m if k in parents else m
            return {nodes[k].get('name'):v for k,v in world.items()}
        G=np.array([[.4,0,0,0],[0,0,.4,0],[0,-.4,0,0],[0,0,0,1]])
        ref=pose(None)
        bind=scene.world(None,0)
        indices={i:scene.nodes[i]['name'].split('.')[0] for sid in (2,3,4) for i in scene.doc['skins'][sid]['joints']}
        indices={i:n for i,n in indices.items() if n in ref}
        self.frames=[]
        for f in range(21):
            target=pose(f)
            self.frames.append({i:Matrix((G@target[n]@np.linalg.inv(ref[n])@np.linalg.inv(G)@bind[i]).tolist()) for i,n in indices.items()})
        self.cache={}

    def sample(self,phase):
        from mathutils import Matrix
        phase=round(phase%1,7)
        if phase in self.cache:return self.cache[phase]
        at=20*phase
        left=min(19,int(at));weight=at-left
        # The assembled converter dropped the terminal key and duplicated the middle poses.
        # Keep the coupled rider's valid seat-relative motion, closing onto the actual first key.
        if phase<=.875:
            original=self.scene.world('run',phase/3)
        else:
            qa=self.scene.world('run',7/24);qb=self.scene.world('run',0)
            original=np.asarray([np.asarray(Matrix(a.tolist()).lerp(Matrix(b.tolist()),(phase-.875)/.125)) for a,b in zip(qa,qb)])
        out=original.copy()
        for i,a in self.frames[left].items():
            out[i]=np.asarray(a.lerp(self.frames[left+1][i],weight))
        seat=next(i for i,n in enumerate(self.scene.nodes) if n['name']=='prop_rider')
        correction=out[seat]@np.linalg.inv(original[seat])
        for i,n in enumerate(self.scene.nodes):
            j=self.scene.parents.get(i)
            while j is not None:
                if j==seat:
                    out[i]=correction@original[i]
                    break
                j=self.scene.parents.get(j)
        self.cache[phase]=out
        return out
