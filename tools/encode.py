"""Host: one color and three monochrome choices. 720x480 row-major RGB."""
from pathlib import Path
from color_v2 import color_v2,codes
from bw import dither
d=Path(__file__).parent
rgb=(d/'input.rgb').read_bytes()
if len(rgb)!=720*480*3:raise ValueError('720x480 RGB888 required')
def emit(name,raw,p):
    folder=d.parent/'assets'/name
    folder.mkdir(exist_ok=True,parents=True)
    (folder/'image.inc').write_text('\n'.join(','.join(map(str,raw[j:j+30]))+',' for j in range(0,len(raw),30)))
    (folder/'image.bin').write_bytes(raw)
    (folder/'spi.bin').write_bytes(bytes(16*codes[a]+codes[b] for a,b in zip(p[::2],p[1::2])))
    print(name,len(raw),flush=True)
p=color_v2(rgb)
emit('color_v2',bytes(36*a+6*b+c for a,b,c in zip(p[::3],p[1::3],p[2::3])),p)
gray=bytes(round(.299*r+.587*g+.114*b) for r,g,b in zip(rgb[::3],rgb[1::3],rgb[2::3]))
for m in ('fs','blue','dbs'):
    b=dither(gray,720,480,m)[::-1]
    raw=bytes(sum(b[j+k]<<(7-k) for k in range(8)) for j in range(0,len(b),8))
    emit('bw_'+m,raw,bytes(1-x for x in b))
