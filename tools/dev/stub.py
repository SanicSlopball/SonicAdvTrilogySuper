#!/usr/bin/env python3
"""stub.py ADDR DESTROYALL CREATE ARG0 [cur:idx ...] [bgsc] -> prints ADDR:HEXBYTES
Thumb stub (headless test aid): TasksDestroyAll(); queue cursors = indexes; gBgSpritesCount = 0; CREATE(ARG0); return."""
import sys, struct
addr=int(sys.argv[1],16); destroy=int(sys.argv[2],16); create=int(sys.argv[3],16); arg=int(sys.argv[4],16)
pairs=[tuple(int(x,16) for x in p.split(':')) for p in sys.argv[5].split(',')] if len(sys.argv)>5 and sys.argv[5] else []
bgsc=int(sys.argv[6],16) if len(sys.argv)>6 else 0
code=[]; lits=[]
def lit(v):
    if v not in lits: lits.append(v)
    return ('lit',lits.index(v))
def ldr(rd,v): code.append(('ldr',rd,lit(v)))
code.append(0xB510); code.append(0x2400)
code.append(0x2000); ldr(1,0xFFFF)   # TasksDestroyAll() = TasksDestroyInPriorityRange(0, 0xFFFF)
ldr(3,destroy|1); code.append(('bl','callr3'))
for cur,idx in pairs:
    ldr(1,cur); ldr(0,idx); code+= [0x7800,0x7008]
if bgsc: ldr(0,bgsc); code.append(0x7004)
ldr(0,arg); ldr(3,create|1); code.append(('bl','callr3'))
# the hijacked task: if its main is still this stub (TasksDestroyAll left it: list sentinels / outside the task loop), give it back its own main (word at ADDR-4)
cur=int(sys.argv[7],16)
ldr(0,cur); code.append(0x6800)            # r0 = gCurTask
code.append(0x6882)                        # ldr r2,[r0,#8]
ldr(3,addr|1); code.append(0x429A)         # cmp r2,r3
code.append(('bne','skip'))
ldr(1,addr-4); code.append(0x6809)         # r1 = saved main
code.append(0x6081)                        # str r1,[r0,#8]
skip=len(code)
code += [0xBC10,0xBC01,0x4700]
callr3=len(code); code.append(0x4718)
# layout: each item is 1 halfword except bl (2)
pcs=[];pc=addr
for c in code: pcs.append(pc); pc+= 4 if isinstance(c,tuple) and c[0]=='bl' else 2
if pc%4: code.append(0x46C0); pcs.append(pc); pc+=2
pool=pc
out=b''
for c,p in zip(code,pcs):
    if isinstance(c,int): out+=struct.pack('<H',c)
    elif c[0]=='ldr':
        la=pool+4*c[2][1]; imm=(la-((p+4)&~3))//4; assert 0<=imm<256
        out+=struct.pack('<H',0x4800|(c[1]<<8)|imm)
    elif c[0]=='bne':
        t=pcs[skip]; o=(t-(p+4))>>1; assert 0<=o<128
        out+=struct.pack('<H',0xD100|(o&0xFF))
    elif c[0]=='bl':
        t=pcs[callr3]; o=(t-(p+4))>>1
        out+=struct.pack('<HH',0xF000|((o>>11)&0x7FF),0xF800|(o&0x7FF))
for v in lits: out+=struct.pack('<I',v)
print('%08X:%s'%(addr,out.hex()))
