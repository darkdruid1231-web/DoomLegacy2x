#!/usr/bin/env python3
"""Write a PWAD holding one seeded random-input Hexen demo lump (XDEMO).

usage: gen_hexen_demo.py <out.wad> <map> <seed> <tics> [skill=3] [class=0] [players=1]

Hexen demo format: header skill, episode(1), map, then 8 x (in-game byte, class byte); one tic is 6 bytes
(forward, side, turn, buttons, look/fly, artifact); 0x80 ends the demo. The weapon is a button field, and Hexen
has four weapons, so the index is 0..3 (4..7 read outside weaponowned in vanilla).
"""
import random
import struct
import sys

out, mp, seed, tics = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
skill = int(sys.argv[5]) if len(sys.argv) > 5 else 3
cls = int(sys.argv[6]) if len(sys.argv) > 6 else 0
np_ = int(sys.argv[7]) if len(sys.argv) > 7 else 1
r = random.Random(seed)
b = bytearray([skill, 1, mp])
for i in range(8):
    b += bytes([1 if i < np_ else 0, (cls + i) % 3])
st = [[0, 0, 0, 0, 0, 0] for _ in range(np_)]
for t in range(tics):
    for pl in range(np_):
        fwd, side, turn, btn, hold, _ = st[pl]
        if hold == 0:
            hold = r.randint(5, 40)
            fwd = r.choice([0, 25, 50, 50, 50, -25])
            side = r.choice([0, 0, 24, -24, 40, -40])
            turn = r.choice([0, 0, 0, 3, -3, 10, -10, 40, -40])
            btn = 0
            if r.random() < 0.5:
                btn |= 1  # fire
            if r.random() < 0.08:
                btn |= 2  # use
            if r.random() < 0.1:
                btn |= 4 | (r.randint(0, 3) << 3)  # change weapon
        hold -= 1
        st[pl] = [fwd, side, turn, btn, hold, 0]
        b += struct.pack('<bbBBBB', fwd, side, turn & 0xff, btn & 0xff, 0, 0)
b.append(0x80)
lump = bytes(b)
open(out, 'wb').write(b'PWAD' + struct.pack('<ii', 1, 12 + len(lump)) + lump + struct.pack('<ii8s', 12, len(lump), b'XDEMO'))
