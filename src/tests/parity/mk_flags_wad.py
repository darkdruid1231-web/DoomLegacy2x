#!/usr/bin/env python3
"""Build a PWAD whose E1M1 runs an FS script that exercises objflag2/objeflag/lineflag.

usage: mk_flags_wad.py <DOOM1.WAD> <ignored> <out.wad>

The map geometry is E1M1 from the shareware IWAD (only the player start is kept in THINGS).
The FS script spawns a zombieman and two MT_NODE things, links them with setnodenext, and
prints a line each time a node script fires.  <node_mobjtype> differs between engines
(1x MT_NODE=147, 2x MT_NODE=148), see task "FS mobj type numbers".
Scripts register when execution reaches them, so the script blocks come first (1x t_spec.c:338).
"""
import struct, sys

iwad, node, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
d = open(iwad, 'rb').read()
n, off = struct.unpack('<ii', d[4:12])
L = []
for i in range(n):
    p, s, nm = struct.unpack('<ii8s', d[off + 16 * i:off + 16 * i + 16])
    L.append((nm.rstrip(b'\0').decode(), p, s))
i = [x[0] for x in L].index('E1M1')

info = """[level info]
levelname = FS flag test
[scripts]
mobj mon;
mon = spawn(1, 3056, -3584, 0);
print("T flags2 set=", objflag2(mon, 21, 1), "\\n");
print("T flags2 get=", objflag2(mon, 21), "\\n");
print("T eflags untouched=", objeflag(mon, 21), "\\n");
print("T eflags set=", objeflag(mon, 14, 1), "\\n");
print("T flags2 untouched=", objflag2(mon, 14), "\\n");
print("T flags2 clear=", objflag2(mon, 21, 0), "\\n");
print("T flags2 range=", objflag2(mon, 40), "\\n");
print("T line set=", lineflag(0, 13, 1), "\\n");
print("T line clear=", lineflag(0, 13, 0), "\\n");
print("T end\\n");
"""
lumps = [('E1M1', info.encode())]
for k in range(1, 11):
    nm, p, s = L[i + k]
    data = d[p:p + s]
    if nm == 'THINGS':
        t = [struct.unpack('<hhhhh', data[10 * j:10 * j + 10]) for j in range(s // 10)]
        data = b''.join(struct.pack('<hhhhh', *x) for x in t if x[3] == 1)  # player 1 start only
    lumps.append((nm, data))

body, dirs, pos = b'', [], 12
for nm, data in lumps:
    dirs.append((pos, len(data), nm))
    body += data
    pos += len(data)
dd = b''.join(struct.pack('<ii8s', p, s, nm.encode().ljust(8, b'\0')) for p, s, nm in dirs)
open(out, 'wb').write(b'PWAD' + struct.pack('<ii', len(lumps), pos) + body + dd)
