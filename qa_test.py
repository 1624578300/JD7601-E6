import sys,struct,subprocess
from pathlib import Path
sys.path.insert(0,'work/emulator')
from unicorn import *
from unicorn.arm_const import *
base=sys.argv[1]
sym={v[2]:int(v[0],16) for l in subprocess.check_output(['arm-none-eabi-nm',base+'.elf']).decode().splitlines() if len(v:=l.split())==3}
def reference():
 pairs=bytes.fromhex("01 23 56 10 32 65 15 62")
 out=bytearray()
 for row in range(720):
  for x in range(240):
   if row<4:v=51
   elif row>=712:v=85
   elif x<3:v=0
   elif x>=235:v=102
   elif x<23:v=51 if row>>((x-3)//2)&1 else 17
   elif row%12 in [0,11]:v=pairs[(5*x+3*row+x//8)%8]
   elif x<80:v=1 if x%2!=row%2 else 16
   elif x<160:v=34 if x//8%2!=row//16%2 else 85
   else:v=pairs[(x+row//4+x//16)%8]
   out.append(v)
 return bytes(out)
gold=reference()
from collections import Counter
hist=Counter(n for b in gold for n in (b>>4,b&15))
assert set(hist)=={0,1,2,3,5,6} and len(gold)==172800
for row in range(4,712):
 assert sum((gold[row*240+3+2*i]==51)<<i for i in range(10))==row
print('pixel histogram',hist)
tag=2166136261
for byte in gold:tag=((tag^byte)*16777619)&0xffffffff
if '--export' in sys.argv:Path('outputs/E6-preflight.bin').write_bytes(gold)
print('reference',len(gold),hex(tag))
def run(case,expected,mask,off=0):
 u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
 A=0x50000000;B=A+1024;spi=0x40013000;end=0x801f000
 for x,n in [(0x8000000,0x20000),(0x20000000,0x10000),(0x40000000,0x30000),(A,4096)]:u.mem_map(x,n)
 u.mem_write(0x8000000,Path(base+'.bin').read_bytes())
 def rd(x):return int.from_bytes(u.mem_read(sym[x] if isinstance(x,str) else x,4),'little')
 def wr(x,n):u.mem_write(x,struct.pack('<I',n))
 u.mem_write(sym['_sdata'],bytes(u.mem_read(sym['_sidata'],sym['_edata']-sym['_sdata'])))
 wr(spi+8,2)
 wr(sym['epd_use_dma'],dma)
 payload=bytearray()
 cs_lengths=[]
 cs_start=None
 clkcheck=[2]
 state=[]
 def cr1(u,access,address,size,value,data):
  if rd(spi+4)&2:
   if value&64:
    assert rd(0x40020008)&1
    emulate_dma(u,access,address,size,2,data)
   else:
    assert not (rd(0x40020008)&1) and not rd(spi+8)&(0x1800|128)
 def cr2(u,access,address,size,value,data):
  if value&2 or rd(spi+4)&2:
   assert not rd(spi)&64
   assert bool(value&2)==bool(rd(0x40020008)&1)
 u.hook_add(UC_HOOK_MEM_WRITE,cr1,begin=spi,end=spi)
 u.hook_add(UC_HOOK_MEM_WRITE,cr2,begin=spi+4,end=spi+4)

 pattern=case in ('bw','roi','pattern','repeat','mosaic','center')
 if case in ('mosaic','center'):
  assert rd('epd_test_pattern')==(4 if '--bw' in sys.argv else 3 if '--center' in sys.argv else 2)
  wr(sym['epd_test_pattern'],3 if case=='center' else 2)
 else:wr(sym['epd_test_pattern'],4 if case=='bw' else int(pattern))
 def dr(u,access,address,size,value,data):
  assert size==1 and pin[A,4]==0 and rd(spi+4)&0xf00==0x700
  if phase==16 and pin[B,0]:
   payload.append(value)
 def clear(u,access,address,size,value,data):
  if value&1:
   assert not rd(0x40020008)&1 and not rd(spi+4)&2
   wr(0x40020000,0)
 u.hook_add(UC_HOOK_MEM_WRITE,clear,begin=0x40020004,end=0x40020004)
 u.hook_add(UC_HOOK_MEM_WRITE,dr,begin=spi+12,end=spi+12)
 def signal(u,access,address,size,value,data):
   elapsed=clock-at
   duration={4:18,18:4100,2:18}.get(phase,0)
   if case=='short' and phase==18:duration=100
   if case=='normal28' and phase==18:duration=28844
   if case.startswith('pulse') and phase==18:
    duration=28844
    if 4000<=elapsed<4000+int(case[5:]):duration=0
   if case=='lateoff' and phase==18:duration=60000
   if case in ('high'+str(phase),'high'):duration=0
   if case=='low'+str(phase) or (case=='stuck' and phase in (18,2)):duration=100000
   v=2*pin.get((B,1),0)+4*int(elapsed>=duration)
   if case=='glitch' and phase==7 and 6<=elapsed<10:v^=6
   wr(B+16,v)
 def emulate_dma(u,access,address,size,value,data):
   if value&2:
    assert rd(0x40020800)==17 and rd(0x4002000c)==2880 and rd(0x40020010)==spi+12
    assert rd(0x40020008)==0x91 and pin[A,4]==0 and pin[B,0]==1
    assert rd(0x40020000)==0
    count=rd(0x4002000c)
    if case=='dma17' and blocks==17:
     wr(0x40020000,8);wr(0x4002000c,793);return
    if case=='dma17' or not case.startswith('dma'):
     payload.extend(u.mem_read(rd(0x40020014),count))
     wr(0x4002000c,0)
    if case=='dmaboth':
     wr(0x40020000,10);wr(0x4002000c,0);return
    if case=='dmaleft':
     wr(0x40020000,2);return
    wr(0x40020000,8 if case=='dmaerr' else 0 if case=='dmatimeout' else 2)
 u.hook_add(UC_HOOK_MEM_READ,signal,begin=B+16,end=B+16)

 transitions=[];clock=0xffffff80;phase=0;at=0;log=[];blocks=0;pin={}
 def hook(u,pc,size,n):
  nonlocal clock,phase,at,blocks,cs_start
  a,b,c=[u.reg_read(i) for i in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2)]
  ret=0
  if n=='HAL_GetTick':
   clock+=1;ret=clock&0xffffffff
  elif n=='HAL_Delay':clock+=a
  elif n=='HAL_GPIO_WritePin':
   if a==A and b==16 and phase==16 and pin.get((B,0))==1:
    if not c and cs_start is None:cs_start=len(payload)
    elif c and cs_start is not None:
     cs_lengths.append(len(payload)-cs_start);cs_start=None
   for bit in range(8):
    if b&(1<<bit):pin[a,bit]=c
  elif n=='HAL_GPIO_ReadPin':
   elapsed=clock-at
   duration={4:18,18:4100,2:18}.get(phase,0)
   if case=='short' and phase==18:duration=100
   if case=='normal28' and phase==18:duration=28844
   if case.startswith('pulse') and phase==18:
    duration=28844
    if 4000<=elapsed<4000+int(case[5:]):duration=0
   if case=='lateoff' and phase==18:duration=60000
   if case in ('high'+str(phase),'high'):duration=0
   if case=='low'+str(phase) or (case=='stuck' and phase in (18,2)):duration=100000
   ret=int(elapsed>=duration)
  elif n=='e6_write':
   if c>1:
    assert c==2880 and ((rd(spi)>>3)&7)==clkcheck[0]
    if not pattern:assert u.mem_read(b,c)==bytes([17])*c
    blocks+=1
    if dma or case in ('bw','roi','ok','clear','pattern','repeat','mosaic','center'):return
   else:
    v=u.mem_read(b,1)[0];log.append((a,v))
    if not a:
     phase=v;transitions.append((phase,clock))
    at=clock
    if case=='spi' and phase==4:wr(spi+8,130)
    if case=='spi' and phase==2:wr(spi+8,2)
    return
  u.reg_write(UC_ARM_REG_R0,ret);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
 for name in ('HAL_GetTick','HAL_Delay','HAL_GPIO_WritePin','e6_write'):
  u.hook_add(UC_HOOK_CODE,hook,name,begin=sym[name],end=sym[name])
 def call(name):
  u.reg_write(UC_ARM_REG_SP,0x20008000);u.reg_write(UC_ARM_REG_LR,end|1);u.reg_write(UC_ARM_REG_R0,1)
  u.emu_start(sym['screen_driver_'+name]|1,end,count=40000000)
  assert u.reg_read(UC_ARM_REG_PC)==end
  return u.reg_read(UC_ARM_REG_R0)
 if case=='roi':
  assert call('init')==0
  def rect(x,y,w,h,c):
   addr=0x20006000
   u.mem_write(addr,struct.pack('<HHHHI',x,y,w,h,c))
   for reg,val in [(UC_ARM_REG_SP,0x20008000),(UC_ARM_REG_LR,end|1),(UC_ARM_REG_R0,addr),(UC_ARM_REG_R1,sym['mosaic_block']|1),(UC_ARM_REG_R2,0)]:u.reg_write(reg,val)
   u.emu_start(sym['screen_driver_fill_rect_full']|1,end,count=40000000)
   assert u.reg_read(UC_ARM_REG_PC)==end
   return u.reg_read(UC_ARM_REG_R0)
  assert rect(0,0,0,1,1)==14 and rect(719,479,2,1,1)==14
  assert rect(0,65535,1,2,1)==14 and rect(1,1,1,1,4)==8 and not payload
  for x,y,w,h in [(1,7,716,3),(719,479,1,1),(0,0,1,1)]:
   payload.clear()
   assert rect(x,y,w,h,5)==0
   ref=bytearray(17*[0,3,2,5,6,1][(j//20-i//32+1)%6] for i in range(480) for j in range(360))
   for row in range(y,y+h):
    for col in range(x,x+w):
     k=row*360+col//2
     shift=4 if col%2==0 else 0
     ref[k]=(ref[k]&~(15<<shift))|(5<<shift)
   assert payload==ref
  assert call('deep_sleep')==0
  print('roi',dma,'PASS')
  return
 if pattern:
  def cycle():
   u.reg_write(UC_ARM_REG_SP,0x20008000);u.reg_write(UC_ARM_REG_LR,end|1)
   u.emu_start(sym['run_display_once']|1,end,count=40000000)
   assert u.reg_read(UC_ARM_REG_PC)==end and rd('epd_stage')==4
  cycle()
  if case=='bw':
   cycle()
   assert payload==(Path(__file__).parent/'assets'/sys.argv[2]/'spi.bin').read_bytes()*2
   assert cs_lengths==[2880]*120 and rd('epd_fault')==0
   print('album',dma,'PASS')
   return
  if case in ('mosaic','center'):
   gap=transitions[5][1]-transitions[4][1]
   assert transitions[4][0]==2 and transitions[5][0]==16 and 10000 <= gap < 10100
   colors=[0,3,2,5,6,1]
   expected=bytes(17*colors[(x//20-y//48+1)%6] for y in range(720) for x in range(240))
   second=bytearray([17])*172800
   if case=='center':
    second=bytearray(expected)
    for row in range(180,300):second[row*360+144:row*360+216]=bytes([17])*72
    assert rd(sym['epd_timing']+164)==3
    print('delta bytes',sum(x!=y for x,y in zip(second,expected)))
   assert payload==expected+second and cs_lengths==[2880]*120
   assert log==[(0,233),(1,1)]+[(0,16),(0,4),(0,18),(1,0),(0,2),(1,0)]*2+[(0,7),(1,165)]
   for field in ('epd_color_timing','epd_timing' if case=='center' else 'epd_white_timing'):
    z=sym[field]
    assert rd(z+24)==rd(z+52)==7 and rd(z+148)==172800
   assert rd(sym['epd_timing']+60)==2 and rd('epd_fault')==0
   print(case,dma,'PASS',hex(rd(sym['epd_timing']+156)))
   return
  rc=rd('epd_status')
 else:
  assert call('init')==0
  if case=='clear':
   rc=call('clear_white')
   assert clock-at < 10000 and clock-0xffffff80 < 10000
  else:
   rc=call('fill')
 seen=rd(sym['epd_timing']+24)
 print('trace',case,rd(sym['epd_timing']+12),rd('epd_fault'),pin[B,1],rd('epd_off_status'),flush=True)
 if case.startswith('pulse'):
  if '--filtered' in sys.argv:assert rd(sym['epd_timing']+12)>=28844 and rc==0
  return
 print(dma,case,rc,seen,rd('epd_off_status'),rd('epd_drive_ms'),flush=True)
 assert (rc,seen,rd('epd_off_status'))==(expected,mask,off)
 assert blocks==(17 if case=='dma17' else 1 if case.startswith('dma') else 60)
 assert not (rd(0x40020008)&1 or rd(spi+4)&2)
 if not rc:
  if not pattern:assert call('deep_sleep')==0
  if case in ('ok','clear','pattern','repeat'):assert payload==(gold if pattern else bytes([17])*172800)
  assert rd(0x40020000)==0
  if pattern:assert rd(sym['epd_timing']+156)==tag and cs_lengths==[2880]*60
  assert rd(sym['epd_timing']+148)==172800 and rd(sym['epd_timing']+152)==60
  if case=='glitch':assert rd(sym['epd_timing']+180)==rd(sym['epd_timing']+184)==2
  t=sym['epd_timing']
  assert rd(t+52)==7 and rd(t+56)==dma and rd(t+48)>=rd(t)+rd(t+20)+rd(t+44)
  for i in range(3):
   x=t+76+24*i
   a,b,c,d,e,f,g,h=struct.unpack('<4I4H',u.mem_read(x,24))
   assert a<=b<=c<=d and e==6 and g==2 and h==6,(a,b,c,d,e,f,g,h)
  assert log==[(0,233),(1,1),(0,16),(0,4),(0,18),(1,0),(0,2),(1,0),(0,7),(1,165)]
 else:assert rd('epd_fault')==1 and call('clear_white')==7 and call('init')==7
 assert not rd(spi)&64 and (rd(B)>>4)&3==3
 for port,i in [(A,4),(A,5),(A,7),(B,0),(B,1)]:
  assert pin[port,i]==(1 if not rc and '--high' in sys.argv and (port,i)==(B,1) else 0) and (rd(port)>>(2*i))&3==1
 assert rd('epd_runs')==1
 if case=='dma17':
  t=sym['epd_timing']
  for ptr in (t,sym['epd_history']):
   assert rd(ptr+148)==16*2880 and rd(ptr+152)==16 and rd(ptr+172)==8 and rd(ptr+176)==793
  assert rd(0x40020000)==0 and (0,4) not in log
 elif case.startswith('dma'):
  assert not rd(0x40020000) and (0,4) not in log and not rd(sym['epd_timing']+148)
 if case=='repeat':
  assert rd('epd_runs')==1
  assert rd(sym['epd_history']+212)==0xffffffff
  dis=subprocess.check_output(['arm-none-eabi-objdump','-d','--disassemble=main',base+'.elf']).decode()
  loop=int([x for x in dis.splitlines() if '<run_display_once>' in x][-1].split(':')[0],16)+4
  for k,hz in enumerate([2,4,8,2],1):
   clkcheck[0]={2:4,4:3,8:2}[hz]
   pattern=bool(k%2)
   wr(sym['epd_spi_mhz'],hz);wr(sym['epd_test_pattern'],int(pattern))
   wr(sym['epd_use_dma'],(dma+k)%2);payload.clear();cs_lengths.clear()
   clock+=5000
   prev=rd('previous_pof')
   wr(sym['epd_run_once'],1)
   u.emu_start(loop|1,end,count=1)
   u.emu_start(u.reg_read(UC_ARM_REG_PC)|1,loop,count=40000000)
   assert rd('epd_run_once')==0 and rd('epd_stage')==4
   assert payload==(gold if pattern else bytes([17])*172800) and cs_lengths==[2880]*60
   r=sym['epd_history']+(k%4)*216
   assert rd(r+164)==pattern and rd(r+168)==hz and rd(r+56)==(dma+k)%2
   assert rd(r+212)==(rd('started')+rd(r+76)-prev)&0xffffffff
   assert rd('epd_runs')==k+1
  assert [rd(sym['epd_history']+216*i+196) for i in range(4)]==[5,2,3,4]
 if not rc:
  assert call('init')==0 and rd(spi)&64 and ((rd(B)>>4)&3)==0
  assert all((rd(A)>>(2*i))&3==2 for i in [5,7])
for dma in [0,1]:
 run("mosaic",0,7)
 run("center",0,7)
 run("normal28",0,7)
 run("pulse2",0,7)
 run("pulse4",0,7)
 run("lateoff",5,3,13)
 run("roi",0,7)
 run("bw",0,7)
 run("clear",0,7)
 for args in [('pattern',0,7),('glitch',0,7),('ok',0,7),('high',9,0,11),('high4',9,4),('high18',10,5),('high2',11,3,11),('short',12,7),('low2',6,7,6),('stuck',5,3,6),('spi',1,4)]:
  run(*args)
 if dma:
  run('repeat',0,7)
  run("dmaboth",1,0,7)
  run("dmaleft",1,0,7)
  run("dma17",1,0,7)
  run("dmaerr",1,0,7)
  run("dmatimeout",1,0,7)






