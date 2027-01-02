#!/usr/bin/env python3
"""Algae on a swamp break up where somebody wades, and stay whole elsewhere.

The first level of the shareware Heretic with FLTSLUD1 on every floor.  The player goes forward and comes back the
same way, so that the gap lies in front; once more the player stands still.

Usage: run_swamp.py <2x dir>
"""
import os
import struct
from concurrent.futures import ThreadPoolExecutor

import dltest

d2 = dltest.arg(1)
iwad = os.path.join(d2, "shareware", "HERETIC1.WAD")
if not os.path.exists(iwad) or not os.path.exists(dltest.exe(d2)):
    dltest.skip("skipped: no shareware Heretic or binary")
T = dltest.workdir()
W, H = 320, 200

with open(iwad, "rb") as f:
    data = f.read()
count, at = struct.unpack_from("<ii", data, 4)
table = [struct.unpack_from("<ii8s", data, at + 16 * i) for i in range(count)]
first = [name.rstrip(b"\0") for _, _, name in table].index(b"E1M1")
lumps = []
for start, size, name in table[first:first + 11]:
    name, body = name.rstrip(b"\0").decode(), data[start:start + size]
    if name == "SECTORS":
        body = b"".join(body[i:i + 4] + b"FLTSLUD1" + body[i + 12:i + 26] for i in range(0, size, 26))
    lumps.append((name, body))
swamp = os.path.join(T, "swamp.wad")
dltest.wad(swamp, lumps)


def shot(walks):
    work = os.path.join(T, "walks" if walks else "stands")
    os.mkdir(work)
    env = dltest.environment(work)
    env["SDL_VIDEODRIVER"] = "offscreen"
    frame = os.path.join(work, "frame.ppm")
    keys = "pad:1:on wait:1 pad:1:a wait:1 " + ("pad:1:ly:-32767 wait:40 pad:1:ly:32767 wait:9999" if walks else "wait:9999")
    dltest.run([dltest.exe(d2), "-opengl", "-nosound", "-nomonsters", "-width", str(W), "-height", str(H), "-iwad", iwad,
                "-file", dltest.legacy_wad(d2), swamp, "-warp", "1", "1", "-framedump", frame, "-frametic", "200",
                "-keys", keys, "+gr_liquids", "1", "+viewsize", "11", "+playersprites", "0"],
               cwd=work, log=os.path.join(work, "run.log"), limit=100, env=env)
    said = dltest.read(os.path.join(work, "run.log"), os.path.join(work, "stdout.txt"))
    if not os.path.exists(frame) or "GL init: no errors" not in said:
        return None
    if "no shader for liquids" in said:
        dltest.fail("the shader does not compile")
    with open(frame, "rb") as f:
        return f.read()[15:]


with ThreadPoolExecutor(2) as pool:
    walked, stood = pool.map(shot, (True, False))
if walked is None or stood is None:
    dltest.skip("skipped: no OpenGL without a screen here")


def green(picture, left, right):
    """of the floor in front, between two columns"""
    spots = [W * y + x for y in range(H * 13 // 20, H * 16 // 20) for x in range(left, right)]
    return sum(picture[3 * i + 1] for i in spots) / len(spots)


middle = green(walked, W * 9 // 20, W * 11 // 20), green(stood, W * 9 // 20, W * 11 // 20)
side = green(walked, W * 13 // 20, W * 14 // 20), green(stood, W * 13 // 20, W * 14 // 20)
print("green in front of the player: %.0f after wading, %.0f before; beside that %.0f and %.0f" % (middle + side))
if middle[1] < 15:
    dltest.fail("there are no algae")
if middle[0] > 0.6 * middle[1]:
    dltest.fail("the algae do not break up")
if side[0] < 0.6 * side[1]:
    dltest.fail("the algae are gone beside the path too")
print("PASS")
