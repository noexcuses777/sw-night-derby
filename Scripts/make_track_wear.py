"""Bake a tileable 48 m by 18 m training-wear mask. Values multiply the scanned clay albedo."""
from math import cos, sin, exp, floor, pi, sqrt
from pathlib import Path
from random import Random
import struct
import zlib

def write_wear(path):
    width,height=2048,1024
    img=bytearray(width*height)
    # Bands weave very slightly along the line of travel. Old tracks from
    # earlier meetings extend beyond today's allotted running lanes.
    lanes=[(k-3.5)*1.55 for k in range(8)]
    for x in range(width):
        s=x/width*2*pi
        centers=[p+.12*sin(s*2+j)+.06*sin(s*5+.2*j) for j,p in enumerate(lanes)]
        for y in range(height):
            v=y/height*18
            if v>9:v-=18
            q=min(abs(v-c) for c in centers)
            worn=.10*exp(-q*q/.095)+.025*exp(-q*q/.8)
            img[y*width+x]=int(253*(1-worn))
    rng=Random(57652)
    def stamp(x,y,angle,strength):
        tilt=angle*pi/180
        for yy in range(-6,7):
            for xx in range(-7,8):
                dx,dy=xx*48/width,yy*18/height
                along=(dx*cos(tilt)+dy*sin(tilt))/.086
                side=(-dx*sin(tilt)+dy*cos(tilt))/.070
                radial=sqrt(along*along+side*side)
                if radial>1.16:continue
                # A worn toe and two heels leave an open end on the back.
                ridge=exp(-((radial-.79)/.20)**2) if along>-.32 or abs(side)>.40 else 0.
                index=((y+yy)%height)*width+(x+xx)%width
                img[index]=max(65,int(img[index]-strength*(ridge+.18*exp(-radial*radial/.35))))
    for lane in lanes:
        for visit in range(5):
            s=rng.uniform(0,5.5);offset=rng.uniform(-.63,.63)
            while s<48:
                for foot in range(4):
                    u=s+(0,.58,1.65,2.78)[foot]+rng.uniform(-.18,.18)
                    l=lane+offset+(.19 if foot%2 else -.19)+rng.uniform(-.09,.09)
                    stamp(round(u/48*width),round(l/18*height),rng.uniform(-15,15),rng.uniform(14,62))
                s+=rng.uniform(4.8,6.5)
    def chunk(tag,data):
        return struct.pack(">I",len(data))+tag+data+struct.pack(">I",zlib.crc32(tag+data)&0xffffffff)
    pixels=b"".join(b"\0"+img[k*width:(k+1)*width] for k in range(height))
    path.write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",width,height,8,0,0,0,0))+
                     chunk(b"IDAT",zlib.compress(pixels,8))+chunk(b"IEND",b""))
if __name__=="__main__":
    write_wear(Path(__file__).resolve().parents[1]/"ArtSource/Ground/TrackWear.png")

