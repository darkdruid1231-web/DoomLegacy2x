#!/usr/bin/env python3
"""Write a Heretic demo WAD (lump XDEMO) of seeded random inputs: gen_raven_demo.py out.wad episode map seed tics [skill]
The inputs are repeatable, so 2.x and chocolate-heretic can be given the same play on any map."""
import struct, random, sys
out,ep,mp,seed,tics=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]),int(sys.argv[4]),int(sys.argv[5])
skill=int(sys.argv[6]) if len(sys.argv)>6 else 3
r=random.Random(seed)
b=bytearray([skill,ep,mp,1,0,0,0])
fwd=side=turn=0; btn=0; hold=0
for t in range(tics):
    if hold==0:
        hold=r.randint(5,40)
        fwd=r.choice([0,25,50,50,50,-25]); side=r.choice([0,0,24,-24,40,-40]); turn=r.choice([0,0,0,3,-3,10,-10,40,-40])
        btn=0
        if r.random()<0.5: btn|=1
        if r.random()<0.08: btn|=2
        if r.random()<0.1: btn|=4|(r.randint(0,7)<<3)
    hold-=1
    b+=struct.pack('<bbbBBB',fwd,side,turn,btn&0xff,0,0)
b.append(0x80)
lump=bytes(b)
data=b'PWAD'+struct.pack('<ii',1,12+len(lump))+lump+struct.pack('<ii8s',12,len(lump),b'XDEMO')
open(out,'wb').write(data)
