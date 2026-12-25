from pathlib import Path
import math,random
N=64
L=N*N
def generate():
    pts=set(random.Random(27).sample(range(L),L//10))
    empty=set(range(L))-pts
    field=[0.]*L
    kernel=[(x,y,math.exp(-(x*x+y*y)/(2*1.45**2))) for x in range(-7,8) for y in range(-7,8)]
    def update(i,sign):
        x,y=i%N,i//N
        for dx,dy,k in kernel:field[((y+dy)%N)*N+(x+dx)%N]+=sign*k
    def pop():
        i=max(pts,key=field.__getitem__)
        pts.remove(i);empty.add(i);update(i,-1)
        return i
    def push():
        i=min(empty,key=field.__getitem__)
        pts.add(i);empty.remove(i);update(i,1)
        return i
    for i in pts:update(i,1)
    for _ in range(L):
        if pop()==push():break
    start=pts.copy()
    ranks=[0]*L
    for r in reversed(range(len(start))):ranks[pop()]=r
    pts=start;empty=set(range(L))-pts;field=[0.]*L
    for i in pts:update(i,1)
    for r in range(len(start),L//2):ranks[push()]=r
    pts,empty=empty,pts
    field=[0.]*L
    for i in pts:update(i,1)
    for r in range(L//2,L):ranks[pop()]=r
    assert sorted(ranks)==list(range(L))
    return ranks
