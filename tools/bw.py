"""720x480 Gray8 -> 1bpp panel image. No third-party dependencies."""
import math,struct,zlib,sys
from pathlib import Path
d=Path(__file__).parent
from color_v2 import noise as mask
W,H=720,480
def dither(gray,w,h,method):
    if method=='dbs':
        from dbs import optimize
        return optimize(gray,w,h,dither(gray,w,h,'blue'))
    assert len(gray)==w*h and method in ('fs','blue')
    result=bytearray(w*h)
    row=[0.]*(w+2)
    for y in range(h):
        nxt=[0.]*(w+2)
        step=1 if y%2==0 else -1
        for x in range(w)[::step]:
            i=y*w+x
            if method=='blue':
                result[i]=gray[i]*4096 < (mask[(y%64)*64+x%64]+.5)*255
                continue
            j=x+1
            v=gray[i]+row[j]
            result[i]=v<127.5
            e=(v-(0 if result[i] else 255))/16
            row[j+step]+=7*e
            nxt[j-step]+=3*e
            nxt[j]+=5*e
            nxt[j+step]+=e
        row=nxt
    return result

