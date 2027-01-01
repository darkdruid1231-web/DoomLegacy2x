#!/usr/bin/env python3
"""OpenGL: a railing behind something see-through is still there, and is seen through it.

A room with a railing across it and a spectre in front of the railing, or behind it.  The railing
used to be drawn after the spectre, so all of it that the spectre covered was missing.

Usage: run_gl_smoke_railing.py <DOOM1.WAD> <2x dir>
"""
import os
import struct

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
# Shareware DOOM1.WAD has no MIDGRATE railing texture. Freedoom does.
_wad = open(iwad, "rb").read()
if b"MIDGRATE" not in _wad:
    dltest.skip("skipped: this IWAD has no MIDGRATE railing texture")
T = dltest.workdir()
W, H = 640, 400
RAILING = 0  # y of the railing, the player looks north


def level(railing, spectre):
    things = [(0, -200, 90, 1, 7)] + ([(0, spectre, 90, 58, 7 | 8)] if spectre is not None else [])
    vertexes = [(-256, -256), (-256, RAILING), (-256, 256), (256, 256), (256, RAILING), (256, -256)]
    none, wall, mid = b"-", b"STARTAN3", b"MIDGRATE" if railing else b"-"
    sides = [(0, 0, none, none, wall, s) for s in (0, 1, 1, 1, 0, 0)] + [(0, 0, none, none, mid, s) for s in (0, 1)]
    lines = [(i, (i + 1) % 6, 1, 0, 0, i, 0xffff) for i in range(6)] + [(1, 4, 4, 0, 0, 6, 7)]
    sectors = [(0, 128, b"FLOOR4_8", b"CEIL3_5", 200, 0, 0)] * 2
    return [("E1M1", ""),
            ("THINGS", b"".join(struct.pack("<hhhhh", *t) for t in things)),
            ("LINEDEFS", b"".join(struct.pack("<HHHHHHH", *l) for l in lines)),
            ("SIDEDEFS", b"".join(struct.pack("<hh8s8s8sH", *s) for s in sides)),
            ("VERTEXES", b"".join(struct.pack("<hh", *v) for v in vertexes)),
            ("SEGS", ""), ("SSECTORS", ""), ("NODES", ""),
            ("SECTORS", b"".join(struct.pack("<hh8s8shhh", *s) for s in sectors)),
            ("REJECT", b"\0"), ("BLOCKMAP", "")]


def shot(railing, spectre):
    work = os.path.join(T, "%s%s" % ("railing" if railing else "open", spectre))
    os.mkdir(work)
    pwad, frame = os.path.join(work, "room.wad"), os.path.join(work, "frame.ppm")
    dltest.wad(pwad, level(railing, spectre))
    env = dltest.environment(work)
    env["SDL_VIDEODRIVER"] = "offscreen"
    dltest.run([dltest.exe(d2), "-opengl", "-nosound", "-width", str(W), "-height", str(H), "-iwad", iwad,
                "-file", dltest.legacy_wad(d2), pwad, "-warp", "1", "1", "-framedump", frame, "-frametic", "20",
                "+playersprites", "0", "+notarget"],
               cwd=work, log=os.path.join(work, "run.log"), limit=60, env=env)
    said = dltest.read(os.path.join(work, "run.log"), os.path.join(work, "stdout.txt"))
    if "GL init: no errors" not in said or not os.path.exists(frame):
        dltest.skip("skipped: no OpenGL without a screen here")
    with open(frame, "rb") as f:
        data = f.read()[15:]
    return [data[i:i + 3] for i in range(0, len(data), 3)][W * 100:W * 330]  # no messages, no status bar


rail, empty = shot(True, None), shot(False, None)
bars = [i for i in range(len(rail)) if rail[i] != empty[i]]
if len(bars) < 1000:
    dltest.skip("skipped: this IWAD has no railing texture")

for spectre in (RAILING - 60, RAILING + 60):
    with_rail, without = shot(True, spectre), shot(False, spectre)
    covered = [i for i in bars if without[i] != empty[i]]  # railing and spectre
    if len(covered) < 500:
        dltest.fail("no spectre at the railing")
    gone = sum(with_rail[i] == without[i] for i in covered)
    # what is behind the railing may shine through its soft edges a little
    limit = 0 if spectre < RAILING else 16
    changed = sum(max(abs(a - b) for a, b in zip(with_rail[i], rail[i])) > limit for i in covered)
    print("spectre at %d: covers %d pixels of the railing, %d missing, %d seen through it" %
          (spectre, len(covered), gone, changed))
    if gone > len(covered) // 10:
        dltest.fail("the railing is missing behind the spectre")
    if spectre < RAILING and changed < len(covered) * 9 // 10:
        dltest.fail("the railing is drawn over the spectre in front of it")
    if spectre > RAILING and changed > len(covered) // 10:
        dltest.fail("the spectre behind the railing is drawn over it")
print("PASS")
