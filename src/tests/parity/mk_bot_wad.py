#!/usr/bin/env python3
"""Build a PWAD with E1M1's geometry and a bot scenario: player 1 start, player 2 start (the bot, added at
run time), and a set of pickups in the first rooms. No monsters.

env BOT_SCENARIO=combat adds monsters, =missile imps, a cacodemon, a demon and a barrel,
=weapons the whole arsenal and ammo plus a chaingunner, sergeant, baron and lost soul,
=doors items behind E1M1's doors, lift and walk-over lines.

usage: mk_bot_wad.py <DOOM1.WAD> <out.wad>
"""
import os, struct, sys

iwad, out = sys.argv[1], sys.argv[2]
d = open(iwad, 'rb').read()
n, off = struct.unpack('<ii', d[4:12])
L = []
for i in range(n):
    p, s, nm = struct.unpack('<ii8s', d[off + 16 * i:off + 16 * i + 16])
    L.append((nm.rstrip(b'\0').decode(), p, s))
i = [x[0] for x in L].index('E1M1')

# (x, y, doomednum): positions are bot node positions of E1M1 (the graph is compared by run_botnodes_compare.py)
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
things = [(1056, -3616, 90, 1, 7), (1056, -3488, 90, 2, 7)]
things += [(x, y, 0, t, 7) for x, y, t in ITEMS]
# BOT_SCENARIO=combat adds monsters on the bot's way: zombieman, shotgun guy and imp (all ambush off, skill-any)
if os.environ.get('BOT_SCENARIO') == 'combat':
    things += [(1220, -3500, 180, 3004, 7), (1260, -3440, 180, 9, 7), (1300, -3560, 180, 3001, 7)]
# BOT_SCENARIO=missile: fireball throwers (imps, cacodemon), a barrel and a demon, to test missile avoidance,
# barrel handling and weapon choice
if os.environ.get('BOT_SCENARIO') == 'missile':
    things += [(1200, -3600, 180, 3001, 7), (1260, -3560, 180, 3001, 7), (1150, -3560, 0, 2035, 7),
               (1300, -3500, 180, 3002, 7), (1280, -3620, 180, 3005, 7)]

# BOT_SCENARIO=weapons: the whole arsenal and ammo around the bot's start, a chaingunner, a sergeant, a
# baron and a lost soul to fight with it (weapon choice by range and ammo, chainsaw, rockets, plasma, BFG)
if os.environ.get('BOT_SCENARIO') == 'weapons':
    things += [(1000, -3560, 0, 2002, 7), (1100, -3600, 0, 2003, 7), (1000, -3640, 0, 2004, 7),
               (1100, -3520, 0, 2005, 7), (1000, -3480, 0, 2006, 7), (1150, -3640, 0, 2048, 7),
               (1150, -3480, 0, 2046, 7), (1050, -3680, 0, 2047, 7), (1200, -3640, 0, 2049, 7),
               (1250, -3560, 180, 65, 7), (1300, -3600, 180, 3002, 7), (1330, -3500, 180, 3003, 7),
               (1280, -3440, 180, 3006, 7)]

# BOT_SCENARIO=doors: pickups behind the doors at (2928,-3840) and (1544,-2500), by the lift at (2752,-3048)
# and in the rooms past the walk-over lines, so the bot has to open doors, ride lifts and cross special lines
if os.environ.get('BOT_SCENARIO') == 'doors':
    things = [t for t in things if t[3] != 2 or True]
    things[1] = (2850, -3840, 0, 2, 7)  # the bot starts in front of the door at x=2912..2944
    things = things[:2]  # no pickups at all: the bot looks for special lines instead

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
