#!/usr/bin/env python3
"""Split screen (software): beside each view's small status bar there is the border pattern, and
nothing left over from what was there before the screen was split.

Usage: run_split_bar.py <DOOM1.WAD> <2x dir>
"""
import os

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
W, H = 640, 400


def shot(name, *args):
    frame = os.path.join(T, name + ".ppm")
    dltest.run([dltest.exe(d2), "-headless", "-nomonsters", "-width", str(W), "-height", str(H), "-iwad", iwad,
                "-file", dltest.legacy_wad(d2), "-warp", "1", "1", "-framedump", frame, "-frametic", "90"] + list(args),
               cwd=T, limit=60, env=dltest.environment(home=os.path.join(T, name)))
    if not os.path.exists(frame):
        dltest.fail("%s: no frame" % name)
    with open(frame, "rb") as f:
        return f.read()[15:]


def beside(picture, bottom, rows=20):
    """The left end of the last rows of a view that ends there."""
    return [picture[y * W * 3:(y * W + 100) * 3] for y in range(bottom - 4 - rows, bottom - 4)]


# the whole pattern: a small view with the same border round it
pattern = beside(shot("small", "+viewsize", "5", "+scalestatusbar", "0"), H - 30, 250)
colours = {row[i:i + 3] for row in pattern for i in range(0, 300, 3)}
joined = shot("joined", "-keys", "wait:10 pad:1:on pad:2:on wait:5 pad:1:a wait:5 pad:2:start wait:200")
for view, bottom in (1, H // 2), (2, H):
    rows = beside(joined, bottom)
    if any(row[i:i + 3] not in colours for row in rows for i in range(0, 300, 3)):
        dltest.fail("view %d: there is something else beside the status bar" % view)
print("PASS")
