#!/usr/bin/env python3
"""Build a PWAD for the MBF scenario: ledges, friends, hazards (1x vs 2x state compare).

usage: mk_mbf_wad.py <DOOM1.WAD> <unused> <out.wad>   (same arguments as mk_patrol_wad.py)

The map is E1M1 of the shareware IWAD with its THINGS replaced by the player 1 start and a few
monsters around the narrow platform at x 1344..1376, y -3360..-3264 (a drop of 24 to the west
and 64 to the east).  Sector 5, east of the platform, gets the damaging special 5 so that
monster_avoid_hazards has something to avoid.  Placed things (1x/2x agree on doomednums):
  friend zombieman on the platform, imp west of it, sergeant east of it (in the damage sector),
  friend imp near the player, a helper dog.
"""
import os, struct, sys

iwad, _unused, out = sys.argv[1], sys.argv[2], sys.argv[3]
d = open(iwad, 'rb').read()
n, off = struct.unpack('<ii', d[4:12])
L = []
for i in range(n):
    p, s, nm = struct.unpack('<ii8s', d[off + 16 * i:off + 16 * i + 16])
    L.append((nm.rstrip(b'\0').decode(), p, s))
i = [x[0] for x in L].index('E1M1')

SKILLS = 7
FRIEND = 0x80
things = [  # x, y, angle, type, options
    (1056, -3616, 90, 1, 7),
    (1360, -3312, 180, 3004, SKILLS | FRIEND),  # friend zombieman on the platform
    (1310, -3312, 0, 3001, SKILLS),             # imp west of the platform
    (1410, -3312, 180, 9, SKILLS),              # sergeant east, in the damage sector
    (1100, -3560, 90, 3001, SKILLS | FRIEND),   # friend imp near the player
    (1090, -3600, 90, 888, SKILLS | FRIEND),    # helper dog
]

# MBF_ONLY=1,3 keeps only those monsters (indices into the list above, 1 = first monster)
only = os.environ.get('MBF_ONLY')
if only:
    keep = set(int(x) for x in only.split(','))
    things = [t for k, t in enumerate(things) if k == 0 or k in keep]

lumps = [('E1M1', b'')]
for k in range(1, 11):
    nm, p, s = L[i + k]
    data = d[p:p + s]
    if nm == 'THINGS':
        data = b''.join(struct.pack('<hhhhh', *t) for t in things)
    elif nm == 'SECTORS':
        secs = [list(struct.unpack('<hh8s8shhh', data[26 * j:26 * j + 26])) for j in range(s // 26)]
        secs[5][5] = 5  # damaging floor (10 per 32 tics)
        data = b''.join(struct.pack('<hh8s8shhh', *x) for x in secs)
    lumps.append((nm, data))

body, dirs, pos = b'', [], 12
for nm, data in lumps:
    dirs.append((pos, len(data), nm))
    body += data
    pos += len(data)
dd = b''.join(struct.pack('<ii8s', p, s, nm.encode().ljust(8, b'\0')) for p, s, nm in dirs)
open(out, 'wb').write(b'PWAD' + struct.pack('<ii', len(lumps), pos) + body + dd)
