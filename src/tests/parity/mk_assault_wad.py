#!/usr/bin/env python3
"""A corridor for assault:  mk_assault_wad.py <out.wad> [E1M1|MAP01 or several, with commas] [plain|storeys]

Five rooms in a row along x, 512 units deep, everybody starts in the first:
  0 start 256 |gate| 288 first goal at 544 | gate | 832 second goal at 1120, the exit at the far wall 1408
The gates are 32 wide.  The first opens with the attack, the second when the first goal has fallen.
The defenders have a start for each goal, at y 400.  With "plain" nothing is marked and there are no gates.
With "storeys" it is another row: 256 deep water across the way, steps up to a floor in the air with the first goal on it,
and the second goal right below that.  The gate there is a 3D floor, and its picture is a patch that only this file has.
"""
import struct
import sys

out, names = sys.argv[1], (sys.argv[2:] or ["MAP01"])[0].split(",")
plain, storeys, barrier = ("%s" % x in sys.argv[3:] for x in ("plain", "storeys", "barrier"))
hexen = storeys or barrier  # the format
H = 512
walls = [0, 256, 288, 800, 832, 1408]
floors = [(0, 128 if i % 2 else 160, 0) for i in range(5)]  # and the tag
apart, tells = (), {}  # walls with nothing behind, and for a room the kind of floor in the air that it is, and where
if storeys:
    walls = [0, 224, 256, 512, 640, 704, 768, 832, 896, 1408, 1664, 1728, 1792, 1856, 1920]
    floors = [(0, 400, 0), (0, 400, 3), (-260, 400, 2), (0, 400, 0)] + [(24 * i, 400, 0) for i in (1, 2, 3, 4)] + [(0, 400, 1), (0, 400, 0), (104, 120, 0), (-260, -4, 0), (112, 120, 0), (120, 144, 0)]
    apart, tells = (10, 11, 12, 13), {10: (0, 1, b"-"), 11: (20, 2, b"#150"), 12: (0, 1, b"-"), 13: (0, 3, b"-")}  # two end at the same height
rooms = len(walls) - 1
points = [(x, y) for x in walls for y in (0, H)]  # 2i below, 2i + 1 above
lines, sides, segs = [], [], [[] for _ in range(rooms)]


def side(room, upper=b"-"):
    sides.append(struct.pack("<hh8s8s8sh", 0, 0, *([upper, b"-", b"OWNWALL" if storeys else b"STARTAN3"] if room is not None else [b"-"] * 3), room or 0))
    return len(sides) - 1


def line(a, b, front, back=None, special=0, air=None):
    """The front is at the right hand."""
    n = len(lines)
    fs = side(front, air[2] if air else b"-")
    bs = -1 if back is None else side(back)
    flags = 1 if back is None else 4
    if hexen:
        how = (150, 10, air[0], 0, air[1], 0) if air else (121, 0, 0, 1, 0, 0) if barrier and a == 8 and back is not None else (0,) * 6
        lines.append(struct.pack("<3h6B2h", a, b, flags, *how, fs, bs))
    else:
        lines.append(struct.pack("<7h", a, b, flags, special, 0, fs, bs))
    dx, dy = (points[b][0] > points[a][0]) - (points[b][0] < points[a][0]), (points[b][1] > points[a][1]) - (points[b][1] < points[a][1])
    turn = {(0, 1): 0x4000, (1, 0): 0, (0, -1): -0x4000, (-1, 0): -0x8000}
    segs[front].append(struct.pack("<hhhhhh", a, b, turn[dx, dy], n, 0, 0))
    if back is not None:
        segs[back].append(struct.pack("<hhhhhh", b, a, turn[-dx, -dy], n, 1, 0))


for i in range(rooms):
    if i in apart:
        line(2 * i + 1, 2 * i, i - 1)
    line(2 * i, 2 * i + 1, i, i - 1 if i and i not in apart else None)
    line(2 * i + 1, 2 * i + 3, i, air=tells.get(i))
    line(2 * i + 2, 2 * i, i)
line(2 * rooms + 1, 2 * rooms, rooms - 1, special=11)

where = (1152, 256)
things = [(64, 256, 0, 1), (64, 320, 0, 2), (64, 192, 0, 3), (64, 128, 0, 4)]
things += [(1000, 64 + 96 * i, 180, 11) for i in range(4)]
things += [(160, 480, 0, 2008)]  # shells
if storeys:
    things += [(*where, 0, 5150, 120), (*where, 0, 5151), (240, 256, 0, 5160), (1600, 400, 180, 5170), (1600, 400, 180, 5171)]
elif barrier:
    things += [(544, 256, 0, 5150), (1120, 256, 0, 5151), (272, 256, 0, 5160), (740, 256, 180, 5170), (1340, 400, 180, 5171)]
elif not plain:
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
    ("THINGS", b"".join(
        struct.pack("<7h6B", 0, x, y, *(z or [0]), a, t, 0x07E7, *[0] * 6) if hexen else struct.pack("<5h", x, y, a, t, 7) for x, y, a, t, *z in things)),
    ("LINEDEFS", b"".join(lines)),
    ("SIDEDEFS", b"".join(sides)),
    ("VERTEXES", b"".join(struct.pack("<hh", *p) for p in points)),
    ("SEGS", b"".join(s for room in segs for s in room)),
    ("SSECTORS", subs),
    ("NODES", nodes),
    ("SECTORS", b"".join(struct.pack("<hh8s8shhh", low, high, b"FLOOR4_8", b"CEIL3_5", 200, 0, tag) for low, high, tag in floors)),
    ("REJECT", b"\0" * ((rooms * rooms + 7) // 8)),
    ("BLOCKMAP", b""),
] + ([("BEHAVIOR", b"ACS\0\x10\0\0\0" + b"\0" * 16)] if hexen else [])
body, table = b"", b""
for lump, data in [x for name in names for x in [(name, b"")] + lumps]:
    table += struct.pack("<ii8s", 12 + len(body), len(data), lump.encode())
    body += data
if storeys:
    # 64 wide and 256 high, each column two posts
    column = b"".join(bytes([top, 128, 0]) + b"\x60" * 128 + b"\0" for top in (0, 128)) + b"\xff"
    picture = struct.pack("<4h", 64, 256, 0, 0) + b"".join(struct.pack("<i", 8 + 4 * 64 + i * len(column)) for i in range(64)) + column * 64
    for lump, data in (("P_START", b""), ("OWNWALL", picture), ("P_END", b"")):
        table += struct.pack("<ii8s", 12 + len(body), len(data), lump.encode())
        body += data
with open(out, "wb") as f:
    f.write(b"PWAD" + struct.pack("<ii", len(table) // 16, 12 + len(body)) + body + table)
