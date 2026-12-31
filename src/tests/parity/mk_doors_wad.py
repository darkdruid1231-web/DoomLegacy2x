#!/usr/bin/env python3
"""Two corridors, each with a door that opens at the line:  mk_doors_wad.py <out.wad> [first level]

The player starts at x 64, looking east at a door at x 256; behind it the corridor goes on to x 528.
First level: an ordinary door (type 1) whose line has the tag of another sector, which only matters
for lights.  Second level: a generalized Boom door (type 15639) without a tag.
"""
import struct
import sys

out, first = sys.argv[1], (sys.argv[2:] or ["MAP01"])[0]
second = first[:-1] + "2"
H = 128
points = [(0, 0), (0, H), (256, H), (272, H), (528, H), (528, 0), (272, 0), (256, 0)]
# from, to, front sector, back sector
walls = [(0, 1, 0), (1, 2, 0), (2, 3, 1), (3, 4, 2), (4, 5, 2), (5, 6, 2), (6, 7, 1), (7, 0, 0)]

# the three parts, from west to east: (line, side) around each
parts = [[(0, 0), (1, 0), (8, 0), (7, 0)], [(8, 1), (2, 0), (9, 1), (6, 0)], [(9, 0), (3, 0), (4, 0), (5, 0)]]
ends = [w[:2] for w in walls] + [(2, 7), (6, 3)]
segs, ssectors = b"", b""
for part in parts:
    ssectors += struct.pack("<2h", len(part), len(segs) // 12)
    for line, side in part:
        a, b = ends[line][::-1] if side else ends[line]
        dx, dy = points[b][0] - points[a][0], points[b][1] - points[a][1]
        angle = 0x4000 if dy > 0 else -0x4000 if dy < 0 else 0 if dx > 0 else -0x8000
        segs += struct.pack("<6h", a, b, angle, line, side, 0)
nodes = struct.pack("<12h2H", 272, 0, 0, H, H, 0, 272, 528, H, 0, 256, 272, 0x8002, 0x8001)
nodes += struct.pack("<12h2H", 256, 0, 0, H, H, 0, 256, 528, H, 0, 0, 256, 0, 0x8000)


def level(name, kind, tag):
    lines, sides = b"", b""
    for a, b, s in walls:
        lines += struct.pack("<7h", a, b, 1, 0, 0, len(sides) // 30, -1)
        sides += struct.pack("<hh8s8s8sh", 0, 0, b"-", b"-", b"STARTAN3", s)
    for a, b, front in ((2, 7, 0), (6, 3, 2)):  # the faces of the door look away from it
        n = len(sides) // 30
        lines += struct.pack("<7h", a, b, 4, kind, tag, n, n + 1)
        sides += struct.pack("<hh8s8s8sh", 0, 0, b"BIGDOOR2", b"-", b"-", front)
        sides += struct.pack("<hh8s8s8sh", 0, 0, b"-", b"-", b"-", 1)

    def sector(top, tag):
        return struct.pack("<hh8s8shhh", 0, top, b"FLOOR4_8", b"CEIL3_5", 200, 0, tag)

    things = [(64, 64, 0, 1), (64, 100, 0, 2), (64, 28, 0, 3), (100, 28, 0, 4), (64, 64, 0, 11)]
    return [(name, b""),
            ("THINGS", b"".join(struct.pack("<5h", *t, 7) for t in things)),
            ("LINEDEFS", lines), ("SIDEDEFS", sides),
            ("VERTEXES", b"".join(struct.pack("<hh", *p) for p in points)),
            ("SEGS", segs), ("SSECTORS", ssectors), ("NODES", nodes),
            ("SECTORS", sector(H, 0) + sector(0, 0) + sector(H, 7)),
            ("REJECT", b"\0\0"), ("BLOCKMAP", b"")]


body, table = b"", b""
lumps = level(first, 1, 7) + level(second, 15639, 0)
for lump, data in lumps:
    table += struct.pack("<ii8s", 12 + len(body), len(data), lump.encode())
    body += data
with open(out, "wb") as f:
    f.write(b"PWAD" + struct.pack("<ii", len(lumps), 12 + len(body)) + body + table)
