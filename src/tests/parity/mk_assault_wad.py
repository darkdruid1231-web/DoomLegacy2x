#!/usr/bin/env python3
"""A corridor for assault:  mk_assault_wad.py <out.wad> [E1M1|MAP01 or several, with commas] [plain]

Five rooms in a row along x, 512 units deep, everybody starts in the first:
  0 start 256 |gate| 288 first goal at 544 | gate | 832 second goal at 1120, the exit at the far wall 1408
The gates are 32 wide.  The first opens with the attack, the second when the first goal has fallen.
The defenders have a start for each goal, at y 400.  With "plain" nothing is marked and there are no gates.
"""
import struct
import sys

out, names = sys.argv[1], (sys.argv[2:] or ["MAP01"])[0].split(",")
plain = "plain" in sys.argv[3:]
H = 512
walls = [0, 256, 288, 800, 832, 1408]
rooms = len(walls) - 1
points = [(x, y) for x in walls for y in (0, H)]  # 2i below, 2i + 1 above
lines, sides, segs = [], [], [[] for _ in range(rooms)]


def side(room):
    sides.append(struct.pack("<hh8s8s8sh", 0, 0, *([b"-", b"-", b"STARTAN3"] if room is not None else [b"-"] * 3), room or 0))
    return len(sides) - 1


def line(a, b, front, back=None, special=0):
    """The front is at the right hand."""
    n = len(lines)
    fs = side(front)
    bs = -1 if back is None else side(back)
    lines.append(struct.pack("<7h", a, b, 1 if back is None else 4, special, 0, fs, bs))
    dx, dy = (points[b][0] > points[a][0]) - (points[b][0] < points[a][0]), (points[b][1] > points[a][1]) - (points[b][1] < points[a][1])
    turn = {(0, 1): 0x4000, (1, 0): 0, (0, -1): -0x4000, (-1, 0): -0x8000}
    segs[front].append(struct.pack("<hhhhhh", a, b, turn[dx, dy], n, 0, 0))
    if back is not None:
        segs[back].append(struct.pack("<hhhhhh", b, a, turn[-dx, -dy], n, 1, 0))


for i in range(rooms):
    line(2 * i, 2 * i + 1, i, i - 1 if i else None)
    line(2 * i + 1, 2 * i + 3, i)
    line(2 * i + 2, 2 * i, i)
line(2 * rooms + 1, 2 * rooms, rooms - 1, special=11)

things = [(64, 256, 0, 1), (64, 320, 0, 2), (64, 192, 0, 3), (64, 128, 0, 4)]
things += [(1000, 64 + 96 * i, 180, 11) for i in range(4)]
things += [(160, 480, 0, 2008)]  # shells
if not plain:
    things += [(544, 256, 0, 5150), (1120, 256, 0, 5151), (272, 256, 0, 5160), (816, 256, 0, 5161)]
    things += [(740, 400, 180, 5170), (1340, 400, 180, 5171)]

nodes = b""
for i in range(1, rooms):
    # what is to the right of wall i, and all the rest: another node, or the first room
    box = lambda a, b: (H, 0, walls[a], walls[b])
    nodes += struct.pack("<4h8hHH", walls[i], 0, 0, H, *box(i, i + 1), *box(0, i), 0x8000 | i, i - 2 if i > 1 else 0x8000)
subs, first = b"", 0
for s in segs:
    subs += struct.pack("<2h", len(s), first)
    first += len(s)
lumps = [
    ("THINGS", b"".join(struct.pack("<5h", x, y, a, t, 7) for x, y, a, t in things)),
    ("LINEDEFS", b"".join(lines)),
    ("SIDEDEFS", b"".join(sides)),
    ("VERTEXES", b"".join(struct.pack("<hh", *p) for p in points)),
    ("SEGS", b"".join(s for room in segs for s in room)),
    ("SSECTORS", subs),
    ("NODES", nodes),
    ("SECTORS", b"".join(struct.pack("<hh8s8shhh", 0, 128 if i % 2 else 160, b"FLOOR4_8", b"CEIL3_5", 200, 0, 0) for i in range(rooms))),
    ("REJECT", b"\0" * 4),
    ("BLOCKMAP", b""),
]
body, table = b"", b""
for lump, data in [x for name in names for x in [(name, b"")] + lumps]:
    table += struct.pack("<ii8s", 12 + len(body), len(data), lump.encode())
    body += data
with open(out, "wb") as f:
    f.write(b"PWAD" + struct.pack("<ii", len(table) // 16, 12 + len(body)) + body + table)
