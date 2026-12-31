#!/usr/bin/env python3
"""A room for capture the flag:  mk_ctf_wad.py <out.wad> [E1M1|MAP01 or several, with commas] [starts per side: 1 or 3] [posts]

1024 x 512 units, no walls inside.  The blue flag stands at x 160 and the red one at x 864, both at
y 256; blue starts at x 64 and red at x 960, looking at each other and just far enough apart to pass.  The deathmatch starts are in the
corners, so that who starts there has been put in the wrong place.
With "posts" there are three for domination on the way: A at x 256, B at 512, C at 768.
"""
import struct
import sys

out, names = sys.argv[1], (sys.argv[2:] or ["MAP01"])[0].split(",")
offsets = (0, 96, -96) if "3" in sys.argv[3:] else (0,)
W, H, MID = 1024, 512, 512
# clockwise, so that the room is on the right of every line; the two halves are the subsectors
points = [(0, 0), (0, H), (MID, H), (W, H), (W, 0), (MID, 0)]
lines = [(i, (i + 1) % 6) for i in range(6)]
halves = [(2, 3, 4), (5, 0, 1)]  # right, left
turn = {(0, 1): 0x4000, (1, 0): 0, (0, -1): -0x4000, (-1, 0): -0x8000}


def sign(v):
    return (v > 0) - (v < 0)


def seg(i):
    a, b = lines[i]
    d = sign(points[b][0] - points[a][0]), sign(points[b][1] - points[a][1])
    return struct.pack("<hhhhhh", a, b, turn[d], i, 0, 0)


things = [(64, 256, 0, 1), (960, 256, 180, 2), (64, 320, 0, 3), (960, 320, 180, 4)]
things += [(40, 40, 45, 11), (984, 40, 135, 11), (40, 472, 315, 11), (984, 472, 225, 11)]
things += [(64, 239 + d, 0, 5080) for d in offsets] + [(960, 273 + d, 180, 5081) for d in offsets]
away = 256 if len(offsets) > 1 else 0  # for players who wander: closer to the middle
if "posts" in sys.argv[3:]:
    things += [(256 * (i + 1), 256, 0, 5140 + i) for i in range(3)]
things += [(160 + away, 256, 0, 5130), (864 - away, 256, 180, 5131)]

boxes = [(H, 0, MID, W), (H, 0, 0, MID)]
lumps = [
    ("THINGS", b"".join(struct.pack("<5h", x, y, a, t, 7) for x, y, a, t in things)),
    ("LINEDEFS", b"".join(struct.pack("<7h", a, b, 1, 0, 0, i, -1) for i, (a, b) in enumerate(lines))),
    ("SIDEDEFS", struct.pack("<hh8s8s8sh", 0, 0, b"-", b"-", b"STARTAN3", 0) * 6),
    ("VERTEXES", b"".join(struct.pack("<hh", *p) for p in points)),
    ("SEGS", b"".join(seg(i) for half in halves for i in half)),
    ("SSECTORS", struct.pack("<4h", 3, 0, 3, 3)),
    ("NODES", struct.pack("<4h8hHH", MID, 0, 0, H, *(boxes[0] + boxes[1]), 0x8000, 0x8001)),
    ("SECTORS", struct.pack("<hh8s8shhh", 0, 160, b"FLOOR4_8", b"CEIL3_5", 200, 0, 0)),
    ("REJECT", b"\0"),
    ("BLOCKMAP", b""),
]
body, table = b"", b""
lumps = [x for name in names for x in [(name, b"")] + lumps]
for lump, data in lumps:
    table += struct.pack("<ii8s", 12 + len(body), len(data), lump.encode())
    body += data
with open(out, "wb") as f:
    f.write(b"PWAD" + struct.pack("<ii", len(lumps), 12 + len(body)) + body + table)
