#!/usr/bin/env python3
"""Build a PWAD whose E1M1 runs an FS script that exercises the player functions (armor, frags, colour, pitch).

usage: mk_fsfuncs_wad.py <DOOM1.WAD> <ignored> <out.wad>

The map geometry is E1M1 from the shareware IWAD (only the player start is kept in THINGS).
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
levelname = FS func test
[scripts]
print("T armor set=", playerarmor(0, 150), "\\n");
print("T armor get=", playerarmor(0), "\\n");
print("T armor low=", playerarmor(0, 50), "\\n");
print("T frag1=", playeraddfrag(0), "\\n");
print("T frag2=", playeraddfrag(0), "\\n");
print("T frag absent=", playeraddfrag(5), "\\n");
print("T color set=", skincolor(0, 3), "\\n");
print("T color get=", skincolor(0), "\\n");
print("T clocktic running=", clocktic() > 0, "\\n");
print("T things=", mapthings(), "\\n");
print("T cvar none=[", checkcvar("nosuchcvar"), "]\\n");
setcorona(3, 3, "ff00ff00"); setcorona(3, 0, 3); setcorona(999, 3, 1);
print("T setcorona ok\\n");
print("T testloc=", testlocation(playerobj(0)), "\\n");
mobj mon;
mon = spawn(1, 3056, -3584, 0);
print("T prop get=", getobjproperty(mon, 3), "\\n");
setobjproperty(3, 50, mon);
print("T prop set=", getobjproperty(mon, 3), "\\n");
healobj(mon);
print("T heal=", objhealth(mon), "\\n");
healobj(mon, 7);
print("T heal arg=", objhealth(mon), "\\n");
print("T state=", objstate(mon, 13), "\\n");
setfade(1, 2, 3, 0);
playerproperty(0, 100);
playerproperty(1, 9);
playerproperty(2, 1);
playerproperty(2, 0);
sectoreffect(99, 1);
print("T end\\n");
setlinetexture(99, "STARTAN1", 0, 7);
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
