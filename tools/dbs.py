"""Two-scale direct binary search on black coverage. Zero error beyond edges."""
from math import comb,sqrt
from random import Random
def optimize(gray,w,h,start):
    b=bytearray(start)
    n=w*h
    def blur(src,r):
        a=[comb(2*r,i)/4**r for i in range(2*r+1)]
        tmp=[sum(src[y*w+x+k]*a[k+r] for k in range(max(-x,-r),min(w-x,r+1))) for y in range(h) for x in range(w)]
        return [sum(tmp[(y+k)*w+x]*a[k+r] for k in range(max(-y,-r),min(h-y,r+1))) for y in range(h) for x in range(w)]
    def error():return [b[i]-1+gray[i]/255 for i in range(n)]
    scales=[(2,1),(4,2)]
    def report():
        e=error()
        for r,_ in scales:
            print('radius',r,'RMSE',round(255*sqrt(sum(x*x for x in blur(e,r))/n),3),flush=True)
    report()
    g=[0.]*n
    K={}
    for r,weight in scales:
        t=blur(error(),2*r)
        for i in range(n):g[i]+=weight*t[i]
        for y in range(-2*r,2*r+1):
            for x in range(-2*r,2*r+1):
                K[x,y]=K.get((x,y),0)+weight*comb(4*r,x+2*r)*comb(4*r,y+2*r)/16**(2*r)
    taps=[(x,y,y*w+x,v) for (x,y),v in K.items() if v>1e-10]
    def flip(i,s):
        x,y=i%w,i//w
        b[i]^=1
        if 8<=x<w-8 and 8<=y<h-8:
            for _,_,j,v in taps:g[i+j]+=s*v
        else:
            for dx,dy,j,v in taps:
                if 0<=x+dx<w and 0<=y+dy<h:g[i+j]+=s*v
    idx=list(range(n))
    rng=Random(11)
    for it in range(4):
        rng.shuffle(idx)
        changes=0
        for i in idx:
            if gray[i] in (0,255):continue
            x,y=i%w,i//w
            s=1-2*b[i]
            best=2*s*g[i]+K[0,0]
            swap=None
            for dx,dy in ((1,0),(0,1),(-1,0),(0,-1),(1,1),(-1,1),(1,-1),(-1,-1)):
                j=i+dy*w+dx
                if 0<=x+dx<w and 0<=y+dy<h and b[i]!=b[j] and gray[j] not in (0,255):
                    cost=2*(s*(g[i]-g[j])+K[0,0]-K[dx,dy])
                    if cost<best:best,swap=cost,j
            if best < -1e-6:
                flip(i,s)
                if swap is not None:flip(swap,-s)
                changes+=1
        print('pass',it,changes,flush=True)
    report()
    return b
