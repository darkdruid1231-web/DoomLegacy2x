#!/usr/bin/env python3
"""The weapon stands as high in OpenGL as in software, with the status bar and without it.
OpenGL used to put it half a status bar too low, and the bar itself one of its rows.

Usage: run_gl_weapon_height.py <DOOM1.WAD> <2x dir>
"""
import os

import dltest

W, H = 640, 400
iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()


def shot(renderer, viewsize, weapon):
    work = os.path.join(T, "%s%d%d" % (renderer, viewsize, weapon))
    os.mkdir(work)
    env = dltest.environment(work)
    if renderer == "-opengl":
        env["SDL_VIDEODRIVER"] = "offscreen"
    frame = os.path.join(work, "frame.ppm")
    dltest.run([dltest.exe(d2), renderer, "-nosound", "-nomonsters", "-width", str(W), "-height", str(H),
                "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-warp", "1", "1", "-framedump", frame,
                "-frametic", "60", "+viewsize", str(viewsize), "+playersprites", str(weapon and 1)],
               cwd=work, log=os.path.join(work, "run.log"), limit=60, env=env)
    said = dltest.read(os.path.join(work, "run.log"), os.path.join(work, "stdout.txt"))
    if not os.path.exists(frame) or (renderer == "-opengl" and "GL init: no errors" not in said):
        dltest.skip("skipped: no OpenGL without a screen here")
    with open(frame, "rb") as f:
        return f.read()[15:]


def top(renderer, viewsize):
    """The highest row with some of the weapon: where the picture changes when it is not drawn."""
    a, b = shot(renderer, viewsize, 1), shot(renderer, viewsize, 0)
    row = W * 3
    for y in range(H):
        p, q = a[y * row:(y + 1) * row], b[y * row:(y + 1) * row]
        if sum(p[x:x + 3] != q[x:x + 3] for x in range(0, row, 3)) > 1:  # the sight on top is thin
            return y
    dltest.fail("%s: no weapon" % renderer)


for viewsize in (10, 11):
    soft, gl = top("-window", viewsize), top("-opengl", viewsize)
    print("viewsize %d: the weapon starts at row %d in software, %d in OpenGL" % (viewsize, soft, gl))
    if abs(soft - gl) > 4:
        dltest.fail("the weapon is not at the same height")

# the bar at four times its size, where one of its rows cannot be taken for rounding
W, H = 1280, 800
soft, gl = shot("-window", 10, 2), shot("-opengl", 10, 2)


def apart(rows):
    """How much the bar differs if the one of OpenGL is that many pixels lower."""
    return sum(abs(soft[(y * W + x) * 3] - gl[((y + rows) * W + x) * 3])
               for y in range(H - 100, H - 12, 3) for x in range(0, W, 5))


low = min(range(-8, 9), key=apart)
print("the bar is %d pixels lower in OpenGL" % low)
if abs(low) > 1:
    dltest.fail("the status bar is not at the same height")
print("PASS")
