"""Paint the event's saddle cloths from the same OFL Noto Sans KR typeface as the UI."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont

root=Path(__file__).resolve().parents[1]
tile_w,tile_h=384,256
atlas=Image.new('RGB',(tile_w*4,tile_h*4))
font=ImageFont.truetype(str(root/'Content/UI/DerbyKorean.ttf'),225)
for bib in range(1,16):
    tile=Image.new('RGB',(tile_w,tile_h))
    pixels=tile.load()
    for y in range(tile_h):
        for x in range(tile_w):
            weave=((x%3==0)+(y%4==0))*4
            pixels[x,y]=(241-weave,235-weave,212-weave)
    pen=ImageDraw.Draw(tile)
    pen.rectangle((2,2,tile_w-3,tile_h-3),outline=(60,65,48),width=4)
    for x in range(8,tile_w-8,13):
        for y in (8,tile_h-10):pen.line((x,y,x+6,y),fill=(159,129,74),width=2)
    for y in range(8,tile_h-8,13):
        for x in (8,tile_w-10):pen.line((x,y,x,y+6),fill=(159,129,74),width=2)
    txt=str(bib);bounds=pen.textbbox((0,0),txt,font=font,stroke_width=3)
    pos=((tile_w-bounds[2]+bounds[0])*.5-bounds[0],(tile_h-bounds[3]+bounds[1])*.5-bounds[1])
    pen.text(pos,txt,font=font,fill=(15,39,34),stroke_width=3,stroke_fill=(15,39,34))
    idx=bib-1;atlas.paste(tile,((idx%4)*tile_w,(idx//4)*tile_h))
atlas.save(root/'Content/Data/SaddleNumbers.png',optimize=True)
wrapped=Image.new('RGB',atlas.size,(94,22,26))
for idx in range(15):
    x=(idx%4)*tile_w;y=(idx//4)*tile_h
    skirt=Image.new('RGB',(tile_w,tile_h),(105,28,31))
    pen=ImageDraw.Draw(skirt)
    pen.rectangle((3,1,tile_w-4,tile_h-3),outline=(189,151,75),width=4)
    for k in range(-tile_h,tile_w,10):
        pen.line((k,0,k+tile_h,tile_h),fill=(122,39,40),width=1)
        pen.line((k+tile_h,0,k,tile_h),fill=(83,23,30),width=1)
    badge=atlas.crop((x,y,x+tile_w,y+tile_h)).resize((294,167),Image.Resampling.LANCZOS)
    skirt.paste(badge,(44,75));wrapped.paste(skirt,(x,y))
wrapped.save(root/'Content/Data/FittedSaddleNumbers.png',optimize=True)
