"""Author seamless kraft, pigmented kraft and unpainted lining textures at 1K."""
from pathlib import Path
import numpy as np
from PIL import Image

out=Path(__file__).resolve().parents[1]/"ArtSource/DuetHorse/Paper"
out.mkdir(exist_ok=True)
n=1024
rng=np.random.default_rng(78312)
def texture(sx,sy):
    # Periodic Fourier filtering avoids a visible UV boundary between panels.
    x=np.fft.fftfreq(n)[None,:];y=np.fft.fftfreq(n)[:,None]
    f=np.exp(-2*np.pi**2*((sx*x)**2+(sy*y)**2))
    v=np.fft.ifft2(np.fft.fft2(rng.normal(size=(n,n)))*f).real
    return (v-v.mean())/v.std()
def png(name,a):
    Image.fromarray(np.rint(a).clip(0,255).astype(np.uint8)).save(out/(name+".png"))
pulp=.54*texture(2.4,1.25)+.30*texture(10.,4.)+.16*texture(31.,22.)
fibres=texture(5.5,.67)
# Long embedded fibres catch the light, with darker inclusions under the paint.
light=np.maximum(0.,fibres-1.15)
dark=np.maximum(0.,-fibres-1.2)
grain=texture(.5,.6)
marks=3.65*pulp+4.*light-6.5*dark+1.25*grain
for name,base,amount in [('HoneyKraft',(128,74,48),1.04),
                         ('UmberKraft',(110,63,44),.94),
                         ('RawLiner',(206,184,139),1.)]:
    png(name,np.array(base)+amount*marks[:,:,None]*np.array([1.06,1.,.9]))
height=.42*pulp+.7*light-.34*dark+.10*grain
dy=(np.roll(height,-1,0)-np.roll(height,1,0))*.34
dx=(np.roll(height,-1,1)-np.roll(height,1,1))*.34
norm=np.stack((-dx,dy,np.ones_like(dx)),axis=2)
norm/=np.linalg.norm(norm,axis=2,keepdims=True)
png("PulpNormal",127.5*(norm+1))
png("PulpRoughness",220.+3.5*pulp+7.*light-3.*grain)
