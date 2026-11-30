"""Prepare a labelled contact sheet, frames and illustrative contact-triggered mix.

python Scripts/review_fbx_media.py <review scratch> [--sheet-only]
Requires Pillow and NumPy. Use review_fbx_encode.py inside Blender for the MP4.
"""
import json
import sys
import wave
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT=Path(__file__).resolve().parents[1]
TMP=Path(sys.argv[1]).resolve()
OUT=ROOT/'Docs'/'ArtReview'
OUT.mkdir(parents=True,exist_ok=True)
FONT=ROOT/'Content'/'UI'/'DerbyKorean.ttf'
reg=lambda size:ImageFont.truetype(str(FONT),size)
metrics=json.loads((TMP/'motion.json').read_text())
labels={1:'기본 질주',8:'부유 구간',25:'오른팔 들기',44:'세리머니',75:'팔을 내리는 동작',96:'고삐로 복귀'}
contact=Image.new('RGB',(1208,1202),(18,28,27))
d=ImageDraw.Draw(contact)
d.text((20,9),'말·기수 FBX 동작 검수',font=reg(30),fill='#f5f1de')
d.text((20,54),'Blender 3.3.21  /  독립 임포트한 2쌍  /  옆 차선 추월과 세리머니  /  24 fps',
       font=reg(17),fill='#d5cfb8')
for index,(frame,label) in enumerate(labels.items()):
    im=Image.open(TMP/'frames'/f'{frame:04}.png').convert('RGB')
    im=im.resize((578,325),Image.Resampling.LANCZOS)
    x=20+(index%2)*590
    y=90+(index//2)*356
    contact.paste(im,(x,y))
    d.text((x,y+325),f'{(frame-1)/24:.2f} s   {label}',font=reg(17),fill='#e7dfc9')
d.text((20,1168),'0 A.D. art by Wildfire Games  ·  wildfiregames.com  ·  adapted for SW Night Derby  ·  CC BY-SA 3.0',
       font=reg(15),fill='#c2c5ba')
contact.save(OUT/'FBX-contact-sheet.jpg',quality=91,optimize=True)
(OUT/'motion-metrics.json').write_text(json.dumps(metrics,indent=2)+'\n')
if '--sheet-only' in sys.argv:
    sys.exit(0)

labelled=TMP/'labelled'
labelled.mkdir(exist_ok=True)
for frame in range(1,99):
    im=Image.open(TMP/'frames'/f'{frame:04}.png').convert('RGB')
    view=Image.new('RGB',(768,480),(18,28,27))
    view.paste(im,(0,0))
    d=ImageDraw.Draw(view)
    d.text((12,435),'BLENDER 3.3   /   FBX 동작 검수',font=reg(16),fill='#f1ebd7')
    d.text((575,435),f'24 fps     {(frame-1)/24:04.2f} s',font=reg(16),fill='#d3c69b')
    d.text((12,459),'0 A.D. art by Wildfire Games  /  wildfiregames.com  /  adapted for SW Night Derby  /  CC BY-SA 3.0',
           font=reg(11),fill='#c2c5ba')
    view.save(labelled/f'{frame:04}.png')

def wav(name):
    with wave.open(str(ROOT/'AudioSource'/'Waves'/(name+'.wav')),'rb') as f:
        return np.frombuffer(f.readframes(f.getnframes()),dtype='<i2').reshape(-1,f.getnchannels())/32768

rate=44100
mix=np.zeros((round(98*rate/24),2))
for name,volume in [('Race',.40),('Crowd',.11),('Wind',.07)]:
    mix+=wav(name)[:len(mix)]*volume

def insert(source,at,volume,pan):
    start=round(at*rate)
    sl=source[max(-start,0):,0]
    start=max(start,0)
    n=min(len(sl),len(mix)-start)
    if n>0: mix[start:start+n] += sl[:n,None]*volume*np.array([np.sqrt(1-pan),np.sqrt(1+pan)])

gag=wav('Gag01')
insert(gag,.79,.33,0)
# The four phases below are sampled hoof low points. Rendered horse 2 has
# a different animation phase and a quieter position to the listener's right.
for lap in range(-1,9):
    for i,foot in enumerate(metrics['contact'].values()):
        t=(lap+foot['contact_phase'])*14/24
        insert(wav(f'Hoof{(lap+i)%6+1:02}'),t,.25,-.12)
        insert(wav(f'Hoof{(lap+i+2)%6+1:02}'),t-5/24,.107,.44)
mix[:600]*=np.linspace(0,1,600)[:,None]
mix[-5512:]*=np.linspace(1,0,5512)[:,None]
peak=float(abs(mix).max())
if peak>.86: mix*=.86/peak
with wave.open(str(TMP/'illustrative-mix.wav'),'wb') as f:
    f.setparams((2,2,rate,len(mix),'NONE','not compressed'))
    f.writeframes(np.round(mix*32767).astype('<i2').tobytes())
print('Prepared 98 frames, stereo review mix and contact sheet; mix peak',peak)
