"""Sample the native lifted-trunk artistic targets against concrete GLB joint lengths."""
from pathlib import Path
import math
import sys
import numpy as np

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'Scripts'))
from riglab_gltf import Scene

elephant=Scene(root/'ArtSource/EventField/Source/elephant-african-bush.glb')
joints=[41,40,39,38,37,35,34,31,29]
angles=[-8,1,16,31,53,69,79,84]
def smooth(a,b,t):
    u=np.clip((t-a)/(b-a),0,1);return u*u*(3-2*u)
def goal(phase,act,running,finale):
    envelope=smooth(.01,.24,act)*(1-smooth(.72,.99,act))
    t=np.arange(8)/7;beat=2*math.pi*phase;clock=2*math.pi*max(0,act)
    pitch=np.radians(angles+(2+1.7*t)*np.sin(beat-.9*t)*running+
                     envelope*(10 if finale else 7)*np.sin(clock-1.5*t))
    yaw=np.radians(2*np.sin(beat-1.1*t)*running+
                   envelope*(19 if finale else 15)*np.sin(clock-1.15*t))
    return np.array([np.cos(pitch)*np.cos(yaw),np.cos(pitch)*np.sin(yaw),np.sin(pitch)]).T
for clip,kind in [('idle','presentation'),('run','gallop'),('run','signature'),('run','finale')]:
    terms=[]
    for frame in range(96):
        phase=frame/96;act=phase if kind in ('signature','finale') else -1
        w=elephant.world(clip,phase*elephant.duration(clip))
        points=np.array([w[i][:3,3][[2,0,1]]*66 for i in joints]);base=points[0]
        lengths=np.linalg.norm(np.diff(points,axis=0),axis=1)
        dirs=goal(phase,act,clip=='run',kind=='finale')
        lifted=base+np.cumsum(lengths[:,None]*dirs,axis=0)
        tip=lifted[-1]
        err=np.abs(np.linalg.norm(np.diff(np.vstack([base,lifted]),axis=0),axis=1)-lengths).max()
        terms.append([tip[2]-base[2],tip[0]-base[0],np.degrees(np.arcsin(dirs[-1,2])),err])
    samples=np.array(terms)
    print(clip,kind,'tip above root cm',samples[:,0].min().round(2),samples[:,0].max().round(2),
          'ahead cm',samples[:,1].min().round(2),samples[:,1].max().round(2),
          'terminal slope deg',samples[:,2].min().round(2),samples[:,2].max().round(2),
          'max segment drift cm',samples[:,3].max())
    assert (samples[:,:2]>0).all() and samples[:,2].min()>60 and samples[:,3].max()<1e-7
