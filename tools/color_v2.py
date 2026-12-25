from pathlib import Path
from collections import Counter
d=Path(__file__).parent

w,h=720,480

palette=[(0,0,0),(255,255,255),(255,230,0),(220,20,20),(20,80,220),(20,160,60)]
codes=[0,1,2,3,5,6]
from blue import generate
noise=generate()
def clamp(x):return min(255,max(0,x))
def tune(r,g,b):
    # Relative channel allocation, not measured E6 reflectance.
    y=.299*r+.587*g+.114*b
    shade=max(0,1-y/168)
    lift=56*shade*min(1,y/82)
    sat=1.23
    R,G,B=[y+lift+sat*(v-y) for v in (r,g,b)]
    # Light cyan: keep near-neutral whites, increase blue coverage.
    cool=min(1,max(0,(b-r-5)/32))*min(1,max(0,(y-128)/64))
    R-=50*cool
    G-=42*cool
    B+=10*cool
    # Limit complementary ink pairs on foliage and warm shadows.
    leaf=min(1,max(0,(g-r)/24))*min(1,max(0,(g-b)/32))
    R-=16*leaf
    G+=11*leaf
    B-=9*leaf
    warm=min(1,max(0,(r-b)/35))*min(1,max(0,(r-g)/12))*shade
    R+=34*warm
    G+=12*warm
    B-=18*warm
    return tuple(map(clamp,(R,G,B)))
def color_v2(data):
    mode='color'
    pixels=bytearray(w*h)
    row=[[0.,0.,0.] for _ in range(w+2)]
    for y in range(h):
        nxt=[[0.,0.,0.] for _ in range(w+2)]
        step=1 if y%2==0 else -1
        for x in range(w)[::step]:
            i=y*w+x
            j=x+1
            r,g,b=data[3*i:3*i+3]
            if mode=='color':r,g,b=tune(r,g,b)
            else:r=g=b=.299*r+.587*g+.114*b
            R,G,B=[max(0,min(255,v+e)) for v,e in zip((r,g,b),row[j])]
            n=(noise[(y%64)*64+x%64]/4096-.5)*38 if mode=="color" else 0
            rr,gg,bb=R+n,G+n,B+n
            idx=min(range(6 if mode=="color" else 2),key=lambda k:(rr-palette[k][0])**2+(gg-palette[k][1])**2+(bb-palette[k][2])**2)
            pixels[i]=idx
            for k,v in enumerate((R,G,B)):
                e=(v-palette[idx][k])/16
                row[j+step][k]+=7*e
                nxt[j-step][k]+=3*e
                nxt[j][k]+=5*e
                nxt[j+step][k]+=e
        row=nxt
    return pixels[::-1]

