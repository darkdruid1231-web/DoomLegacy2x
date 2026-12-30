#!/usr/bin/env python3
"""OpenGL: a wall stays solid behind the smoke of a shot.  Walls of one patch were drawn after the
sprites, so where a puff was in front of one the wall was missing and what lies behind it showed.

What lies behind differs when the renderer does not skip the hidden parts of the map
(DOOMLEGACY_NOOCCLUDE), so with a hole in the wall the two pictures are not the same.

Usage: run_gl_puff_walls.py <DOOM1.WAD> <2x dir>
"""
import os

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()


def shot(turn, everything):
    """The view after turning for so many tics, walking up to the wall there and shooting it."""
    work = os.path.join(T, "%d%s" % (turn, "all" if everything else ""))
    os.mkdir(work)
    keys = ("wait:10 pad:1:on wait:5 pad:1:a wait:5 pad:1:rx:32767 wait:%d pad:1:rx:0 wait:3 "
            "pad:1:ly:-32767 wait:40 pad:1:rt:32767 wait:200" % turn)
    env = dltest.environment(work, **({"DOOMLEGACY_NOOCCLUDE": 1} if everything else {}))
    env["SDL_VIDEODRIVER"] = "offscreen"
    frame = os.path.join(work, "frame.ppm")
    dltest.run([dltest.exe(d2), "-opengl", "-nosound", "-nomonsters", "-width", "640", "-height", "400",
                "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-warp", "1", "1",
                "-framedump", frame, "-frametic", "130", "-keys", keys],
               cwd=work, log=os.path.join(work, "run.log"), limit=60, env=env)
    said = dltest.read(os.path.join(work, "run.log"), os.path.join(work, "stdout.txt"))
    if "GL init: no errors" not in said or not os.path.exists(frame):
        dltest.skip("skipped: no OpenGL without a screen here")
    with open(frame, "rb") as f:
        return f.read()[15 + 640 * 3 * 90:]  # without the messages at the top


for turn in (6, 42):
    hidden, everything = shot(turn, False), shot(turn, True)
    holes = sum(hidden[i:i + 3] != everything[i:i + 3] for i in range(0, len(hidden), 3))
    if holes > 200:  # an edge may differ by a few
        dltest.fail("turn %d: %d pixels show what is behind the wall" % (turn, holes))
print("PASS")
