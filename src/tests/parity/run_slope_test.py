#!/usr/bin/env python3
"""Slopes of ZDoom maps (Plane_Align, line special 181), as Chex Quest 3 has.

E1M1 in the format of Hexen: all floors are flat but the one behind the first line in front of the player, and
the floor between leans up to it.  Whoever walks there must be as high as the slope is, tic by tic, and both
renderers must get through it.

Usage: run_slope_test.py <DOOM1.WAD> <2x dir>
"""
import os
import re
import struct

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
# The slope is cut out of this IWAD's E1M1. Shareware and registered Doom place the
# first line north of the start differently from Freedoom, so the walk never climbs.
if b"FREEDOOM" not in open(iwad, "rb").read() and b"Outpost Outbreak" not in open(iwad, "rb").read():
    dltest.skip("skipped: slopes is written for Freedoom E1M1 geometry; this IWAD is not Freedoom")
T = dltest.workdir()
RISE = 24
with open(iwad, "rb") as f:
    data = f.read()
count, at = struct.unpack("<ii", data[4:12])
table = [struct.unpack("<ii8s", data[at + 16 * i:at + 16 * i + 16]) for i in range(count)]
first = [n.rstrip(b"\0") for _, _, n in table].index(b"E1M1")
lumps = [(n.rstrip(b"\0").decode(), data[p:p + s]) for p, s, n in table[first + 1:first + 11]]
level = dict(lumps)
start = next(t for t in struct.iter_unpack("<5h", level["THINGS"]) if t[3] == 1)
start = (start[0] + 24, start[1])  # no corner straight ahead
points = list(struct.iter_unpack("<hh", level["VERTEXES"]))
lines = [list(x) for x in struct.iter_unpack("<7H", level["LINEDEFS"])]
sector_of = [struct.unpack_from("<h", level["SIDEDEFS"], k + 28)[0] for k in range(0, len(level["SIDEDEFS"]), 30)]

# the first line north of the player
ahead = []
for number, (v1, v2, _, _, _, s1, s2) in enumerate(lines):
    (x1, y1), (x2, y2) = points[v1], points[v2]
    if s2 != 0xFFFF and sector_of[s1] != sector_of[s2] and min(x1, x2) < start[0] < max(x1, x2):
        y = y1 + (y2 - y1) * (start[0] - x1) / (x2 - x1)
        if y > start[1] + 32:  # far enough to walk a little
            ahead.append((y, number))
_, crossed = min(ahead)
v1, v2, _, _, _, s1, s2 = lines[crossed]
(x1, y1), (x2, y2) = points[v1], points[v2]
dx, dy = x2 - x1, y2 - y1
# the front of a line is to its right
player_in_front = dx * (start[1] - y1) - dy * (start[0] - x1) < 0
near, beyond = (sector_of[s] for s in ((s1, s2) if player_in_front else (s2, s1)))


def side(x, y):
    return dx * (y - y1) - dy * (x - x1)


corners = [points[v] for a, b, _, _, _, p, q in lines
           if near in (sector_of[p], sector_of[q] if q != 0xFFFF else -1) for v in (a, b)]
far = max((side(*p) for p in corners), key=abs)


def height(x, y):
    return RISE * max(0.0, min(1.0, 1 - side(x, y) / far))


level["THINGS"] = struct.pack("<7h6B", 0, start[0], start[1], 0, 90, 1, 0x07E7, 0, 0, 0, 0, 0, 0)
level["LINEDEFS"] = b"".join(
    struct.pack("<3H6B2H", a, b, flags & 0x1FF, 181 if n == crossed else 0,
                (1 if player_in_front else 2) if n == crossed else 0, 0, 0, 0, 0, p, q)
    for n, (a, b, flags, _, _, p, q) in enumerate(lines))
level["SECTORS"] = b"".join(
    struct.pack("<hh8s8shhh", RISE if n == beyond else 0, 200, floor, ceiling, 200, 0, 0)
    for n, (_, _, floor, ceiling, _, _, _) in enumerate(struct.iter_unpack("<hh8s8shhh", level["SECTORS"])))
pwad = os.path.join(T, "slope.wad")
dltest.wad(pwad, [("E1M1", b"")] + [(n, level[n]) for n, _ in lumps] + [("BEHAVIOR", b"ACS\0\x10\0\0\0" + b"\0" * 16)])

work = os.path.join(T, "walk")
os.mkdir(work)
dump = os.path.join(work, "state.txt")
game = [dltest.exe(d2), "-nosound", "-nomonsters", "-iwad", iwad, "-file", dltest.legacy_wad(d2), pwad, "-warp", "1", "1"]
dltest.run(game + ["-headless", "-netmove", "-maxtics", "150", "-statedump", dump], cwd=work,
           log=os.path.join(work, "run.log"), limit=60, env=dltest.environment(work))
places = [tuple(map(float, m)) for m in re.findall(r"^M \d+ (\S+) (\S+) (\S+)", dltest.read(dump), re.M)]
# 16 units before the line the player touches the floor behind it
on_slope = [(x, y, z) for x, y, z in places if abs(side(x, y)) > 17 * (dx * dx + dy * dy) ** 0.5
            and (side(x, y) < 0) == player_in_front]
if len(on_slope) < 10:
    dltest.fail("the player did not walk: %d places" % len(on_slope))
wrong = max(abs(z - height(x, y)) for x, y, z in on_slope)
print("%d places on the slope from %.1f to %.1f, off by up to %.2f" % (len(on_slope), on_slope[0][2], on_slope[-1][2], wrong))
if wrong > 0.1 or on_slope[-1][2] - on_slope[0][2] < 2:
    dltest.fail("the player does not follow the slope")
if max(z for _, _, z in places) != RISE:
    dltest.fail("the player did not get to the floor above")

for renderer in "software", "opengl":
    work = os.path.join(T, renderer)
    os.mkdir(work)
    env = dltest.environment(work)
    env["SDL_VIDEODRIVER"] = "offscreen"
    frame = os.path.join(work, "frame.ppm")
    dltest.run(game + ["-" + renderer, "-width", "640", "-height", "400", "-framedump", frame, "-frametic", "40"],
               cwd=work, log=os.path.join(work, "run.log"), limit=60, env=env)
    if not os.path.exists(frame):
        print("no picture from", renderer)
print("PASS")
