#!/usr/bin/env python3
"""Build a PWAD with E1M1's geometry and a bot scenario: player 1 start, player 2 start (the bot, added at
run time), and a set of pickups in the first rooms. No monsters.

usage: mk_bot_wad.py <DOOM1.WAD> <out.wad>
"""
import struct, sys

iwad, out = sys.argv[1], sys.argv[2]
d = open(iwad, 'rb').read()
n, off = struct.unpack('<ii', d[4:12])
L = []
for i in range(n):
    p, s, nm = struct.unpack('<ii8s', d[off + 16 * i:off + 16 * i + 16])
    L.append((nm.rstrip(b'\0').decode(), p, s))
i = [x[0] for x in L].index('E1M1')

# (x, y, doomednum): positions are bot node positions of E1M1 (the graph is compared by run_botnodes_compare.sh)
ITEMS = [
    (960, -3520, 2011),   # stimpack
    (1536, -3552, 2008),  # shells
    (1856, -2432, 2012),  # medikit
    (2112, -3008, 2018),  # green armor
    (2400, -3520, 2001),  # shotgun
    (2816, -2688, 2007),  # clip
    (3072, -3424, 2014),  # health bonus
    (1856, -2912, 2019),  # blue armor
]
things = [(1056, -3616, 90, 1, 7), (1088, -3616, 90, 2, 7)]
things += [(x, y, 0, t, 7) for x, y, t in ITEMS]

lumps = [('E1M1', b'')]
for k in range(1, 11):
    nm, p, s = L[i + k]
    data = d[p:p + s]
    if nm == 'THINGS':
        data = b''.join(struct.pack('<hhhhh', *t) for t in things)
    lumps.append((nm, data))

body, dirs, pos = b'', [], 12
for nm, data in lumps:
    dirs.append((pos, len(data), nm))
    body += data
    pos += len(data)
dd = b''.join(struct.pack('<ii8s', p, s, nm.encode().ljust(8, b'\0')) for p, s, nm in dirs)
open(out, 'wb').write(b'PWAD' + struct.pack('<ii', len(lumps), pos) + body + dd)
