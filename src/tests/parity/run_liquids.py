#!/usr/bin/env python3
"""Acid on a floor moves and is no longer the picture of the game, unless gr_liquids is off or somebody's
WAD brings a picture of its own: that one stays.

The first level, with NUKAGE1 on every floor, and once with FWATER1: blue water that moves (the
shareware Doom has no picture of water, so it is left out there).  Also once with BFALL1 on every wall, if
the game has that: blood that runs down.

Usage: run_liquids.py <DOOM1.WAD> <2x dir>
"""
import os
import struct
from concurrent.futures import ThreadPoolExecutor

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
W, H = 320, 200
WALLS = range(W * H * 3 // 10, W * H // 2)
LOW = range(W * H * 2 // 3, W * H * 9 // 10)  # the pixels of the floor before the player's feet


def level(flat, wall=None):
    with open(iwad, "rb") as f:
        data = f.read()
    count, at = struct.unpack_from("<ii", data, 4)
    table = [struct.unpack_from("<ii8s", data, at + 16 * i) for i in range(count)]
    first = [name.rstrip(b"\0") for _, _, name in table].index(b"E1M1")
    lumps = []
    for start, size, name in table[first:first + 11]:
        name, body = name.rstrip(b"\0").decode(), data[start:start + size]
        if name == "SECTORS":
            body = b"".join(body[i:i + 4] + flat.ljust(8, b"\0") + body[i + 12:i + 26] for i in range(0, size, 26))
        if name == "SIDEDEFS" and wall:
            wall = wall.ljust(8, b"\0")
            sides = [body[i:i + 30] for i in range(0, size, 30)]
            body = b"".join(s[:4] + b"".join(wall if s[k:k + 1] != b"-" else s[k:k + 8] for k in (4, 12, 20)) + s[28:]
                            for s in sides)
        lumps.append((name, body))
    return lumps


own = [("F_START", b"")] + [("NUKAGE%d" % i, bytes([200]) * 4096) for i in (1, 2, 3)] + [("F_END", b"")]
plain, changed, blue_wad, fall_wad = (os.path.join(T, name) for name in ("plain.wad", "own.wad", "blue.wad", "fall.wad"))
dltest.wad(plain, level(b"NUKAGE1"))
dltest.wad(changed, level(b"NUKAGE1") + own)
dltest.wad(blue_wad, level(b"FWATER1"))
dltest.wad(fall_wad, level(b"FLOOR4_8", b"BFALL1"))
SHOTS = {"off": (plain, 0, 20), "on": (plain, 1, 20), "later": (plain, 1, 60),
         "own, off": (changed, 0, 20), "own, on": (changed, 1, 20)}
with open(iwad, "rb") as f:
    names = f.read()
blue, fall = b"FWATER1\0" in names, b"BFALL1\0" in names
if blue:
    SHOTS.update({"water, off": (blue_wad, 0, 20), "water": (blue_wad, 1, 20), "water, later": (blue_wad, 1, 60)})
if fall:
    SHOTS.update({"fall, off": (fall_wad, 0, 20), "fall": (fall_wad, 1, 20), "fall, later": (fall_wad, 1, 60)})


def shot(name):
    wad, liquids, tic = SHOTS[name]
    work = os.path.join(T, name.replace(", ", "_"))
    os.mkdir(work)
    env = dltest.environment(work)
    env["SDL_VIDEODRIVER"] = "offscreen"
    frame = os.path.join(work, "frame.ppm")
    dltest.run([dltest.exe(d2), "-opengl", "-nosound", "-nomonsters", "-width", str(W), "-height", str(H), "-iwad", iwad,
                "-file", dltest.legacy_wad(d2), wad, "-warp", "1", "1", "-framedump", frame, "-frametic", str(tic),
                "+gr_liquids", str(liquids), "+viewsize", "11", "+playersprites", "0"],
               cwd=work, log=os.path.join(work, "run.log"), limit=100, env=env)
    said = dltest.read(os.path.join(work, "run.log"), os.path.join(work, "stdout.txt"))
    if not os.path.exists(frame) or "GL init: no errors" not in said:
        return None
    if "no shader for liquids" in said:
        dltest.fail("the shader does not compile")
    with open(frame, "rb") as f:
        return f.read()[15:]


with ThreadPoolExecutor(4) as pool:
    pictures = dict(zip(SHOTS, pool.map(shot, SHOTS)))
if any(p is None for p in pictures.values()):
    dltest.skip("skipped: no OpenGL without a screen here")


def differ(a, b, where=LOW):
    """percent of the floor, or what else, that is not the same"""
    a, b = pictures[a], pictures[b]
    return 100.0 * sum(max(abs(a[3 * i + k] - b[3 * i + k]) for k in range(3)) > 6 for i in where) / len(where)


new, moved, kept = differ("off", "on"), differ("on", "later"), differ("own, off", "own, on")
red, green, azure = (sum(pictures["on"][3 * i + k] for i in LOW) for k in range(3))
print("not the old picture: %.0f%%, moved in 40 tics: %.0f%%, own picture changed: %.1f%%" % (new, moved, kept))
if new < 40:
    dltest.fail("the acid looks as before")
if green < 1.5 * max(red, azure):
    dltest.fail("the acid is not green")
if moved < 5:
    dltest.fail("the acid stands still")
if blue and (differ("water, off", "water") < 40 or differ("water", "water, later") < 3):
    dltest.fail("the water looks as before, or stands still: %.0f%%, %.1f%%" %
                (differ("water, off", "water"), differ("water", "water, later")))


def tint(name):
    """how green the walls beside the acid are"""
    red, green, other = (sum(pictures[name][3 * i + k] for i in WALLS) for k in range(3))
    return 2.0 * green / max(1, red + other)


print("walls: green x %.2f, %.2f with the light of the acid" % (tint("off"), tint("on")))
if tint("on") < tint("off") + 0.03:
    dltest.fail("the acid throws no light on the walls")
if fall:
    other, runs = differ("fall, off", "fall", WALLS), differ("fall", "fall, later", WALLS)
    print("blood on the walls: not the old picture: %.0f%%, moved: %.0f%%" % (other, runs))
    if other < 20 or runs < 5:
        dltest.fail("the blood on the walls looks as before, or stands still")
if kept > 0.5:
    dltest.fail("the picture of a WAD was replaced")
print("PASS")
