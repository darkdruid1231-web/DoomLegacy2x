#!/usr/bin/env python3
"""Under water there is fog, and the floor has its own picture; from above something is mirrored.

A player stands on the bed of the river in The Dam, which is brown, in both renderers.  Near the feet it has
to be brown and not the blue of the water, and far away everything has to be blue, or green in OpenGL, where
a river is murkier.  In the pond at the start there is the brown cliff on the other bank in the water, not
only blue.  The pool of the reactor hurts, and one gets out of it.  A barrel that falls into it makes a ring, and a column that stands in it is seen twice.

Usage: run_water.py <DOOM1.WAD> <2x dir> <resources>
"""
import os
import re
import struct

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
resources = dltest.arg(3)
T = dltest.workdir()
W, H = 320, 200
PARTS = "THINGS LINEDEFS SIDEDEFS VERTEXES SEGS SSECTORS NODES SECTORS REJECT BLOCKMAP BEHAVIOR".split()


def level(name, x, y, angle, *more):
    """The Dam with its first start somewhere else, and more things: x, y, height, type"""
    lumps = [("DAM", b"")]
    for part in PARTS:
        with open(os.path.join(resources, "DAM_%s.lmp" % part), "rb") as f:
            data = f.read()
        if part == "THINGS":
            things = [list(struct.unpack_from("<7h6B", data, i)) for i in range(0, len(data), 20)]
            for t in things:
                if t[5] == 1:
                    t[1:5] = [x, y, 0, angle]
            for x1, y1, up, kind in more:
                things.append([0, x1, y1, up, 0, kind, 0x07E7, 0, 0, 0, 0, 0, 0])
            data = b"".join(struct.pack("<7h6B", *t) for t in things)
        lumps.append((part, data))
    body, table = b"", b""
    for lump, data in lumps:
        table += struct.pack("<ii8s", 12 + len(body), len(data), lump.encode())
        body += data
    path = os.path.join(T, name + ".wad")
    with open(path, "wb") as f:
        f.write(b"PWAD" + struct.pack("<ii", len(lumps), 12 + len(body)) + body + table)
    return path


def shot(name, wad, opengl, tic=12):
    work = os.path.join(T, name)
    os.mkdir(work)
    env = dltest.environment(work)
    if opengl:
        env["SDL_VIDEODRIVER"] = "offscreen"
    frame = os.path.join(work, "frame.ppm")
    dltest.run([dltest.exe(d2), "-opengl" if opengl else "-headless", "-nosound", "-nomonsters", "-width", str(W),
                "-height", str(H), "-iwad", iwad, "-file", dltest.legacy_wad(d2), wad, "-warp", "911",
                "-framedump", frame, "-frametic", str(tic), "+viewsize", "11"],
               cwd=work, log=os.path.join(work, "run.log"), limit=100, env=env)
    if not os.path.exists(frame):
        return None
    with open(frame, "rb") as f:
        return f.read()[-W * H * 3:]


def color(picture, x0, y0, x1, y1):
    """average red, green and blue of a part of it, in percent of its size"""
    sums = [0, 0, 0]
    for y in range(H * y0 // 100, H * y1 // 100):
        row = picture[(y * W + W * x0 // 100) * 3:(y * W + W * x1 // 100) * 3]
        for k in range(3):
            sums[k] += sum(row[k::3])
    n = (H * y1 // 100 - H * y0 // 100) * (W * x1 // 100 - W * x0 // 100)
    return [round(s / n) for s in sums]


def changed(a, b, x0, y0, x1, y1):
    """how many percent of the pixels in a part of it are not the same"""
    n = same = 0
    for y in range(H * y0 // 100, H * y1 // 100):
        for x in range(W * x0 // 100, W * x1 // 100):
            at = (y * W + x) * 3
            n += 1
            same += max(abs(a[at + k] - b[at + k]) for k in range(3)) < 6
    return 100 - 100 * same // n


pool, work = level("pool", 11560, 2000, 90), os.path.join(T, "pool_work")
os.mkdir(work)
dltest.run([dltest.exe(d2), "-headless", "-nosound", "-nomonsters", "-iwad", iwad, "-file", dltest.legacy_wad(d2), pool,
            "-warp", "911", "-statedump", os.path.join(work, "dump.txt"), "-keys", "wait:20 pad:1:deck wait:60 "
            "pad:1:lt:32767 wait:60 pad:1:ly:-32768 wait:60 pad:1:ly:0 quit"],
           cwd=work, log=os.path.join(work, "run.log"), limit=100, env=dltest.environment(work))
with open(os.path.join(work, "dump.txt")) as f:
    me = [list(map(float, x.split())) for x in re.findall(r"^M 1 (.*)$", f.read(), re.M)]
print("pool: from height %d to %d, health %d" % (min(m[2] for m in me), me[-1][2], me[-1][3]))
if me[-1][3] > 80:
    dltest.fail("the pool of the reactor does not hurt")
if me[-1][2] < 110:
    dltest.fail("no way out of the pool of the reactor")
river, pond = level("river", 15889, 5437, 180), level("pond", 3200, 5900, 280)
barrel = level("barrel", 3200, 5900, 280, (3250, 5720, 150, 2035))
column, alone = level("column", 3250, 6100, 280, (3190, 5620, 0, 48)), level("alone", 3250, 6100, 280)
done = 0
for kind, opengl in (("software", False), ("OpenGL", True)):
    under, above = shot(kind + "_river", river, opengl), shot(kind + "_pond", pond, opengl)
    if under is None or above is None:
        if opengl:
            continue  # no OpenGL without a screen here
        dltest.fail("no picture from the software renderer")
    done += 1
    bed, far, water = color(under, 62, 75, 98, 82), color(under, 10, 52, 90, 55), color(above, 20, 60, 40, 70)
    print("%s: bed %s, far away %s, pond %s" % (kind, bed, far, water))
    if bed[0] <= bed[2]:
        dltest.fail(kind + ": the floor under water is not brown")
    if max(far[1:]) < 1.5 * far[0] or max(far[1:]) < 40:
        dltest.fail(kind + ": far away under water there is not the color of the water")
    if water[0] * 1.6 < water[2]:
        dltest.fail(kind + ": the cliff is not in the water of the pond")
    still, ring = shot(kind + "_still", pond, opengl, 50), shot(kind + "_ring", barrel, opengl, 50)
    water, wall = changed(still, ring, 15, 60, 33, 72), changed(still, ring, 5, 10, 95, 45)
    print("%s: a barrel in the pond changes %d %% of the water beside it, %d %% of the cliff" % (kind, water, wall))
    if water < 10 or wall > 2:
        dltest.fail(kind + ": no ring on the pond")
    with_it, without = shot(kind + "_column", column, opengl), shot(kind + "_alone", alone, opengl)
    image, beside = changed(with_it, without, 55, 60, 56, 69), changed(with_it, without, 62, 60, 80, 69)
    print("%s: a column changes %d %% of the water below it, %d %% beside that" % (kind, image, beside))
    if image < 70 or beside > 5:
        dltest.fail(kind + ": the column in the pond is not mirrored")
if not done:
    dltest.skip("skipped")
print("PASS")
