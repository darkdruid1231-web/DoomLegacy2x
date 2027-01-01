#!/usr/bin/env python3
"""OpenGL-vs-software parity test (guards the bug where render_opengl remapped linedef vertices to
renumbered GL vertices, scrambling collision geometry).

For each map it runs the engine twice with -statedump (software, then -opengl) and requires:
identical linedef geometry hash ("E geom linehash=..."), and identical player trajectory under a
forced walk (-dumpwalk).

Usage: gl_vs_soft_parity.py <doomlegacy binary>
Environment: DOOMLEGACY_IWAD (DOOM2.WAD), optional DOOMLEGACY_PHOBIA (phobiata.wad)
Exit 77 = skipped.
"""
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "parity"))
import dltest  # noqa: E402

binary = os.path.abspath(dltest.arg(1))
iwad = os.environ.get("DOOMLEGACY_IWAD", "")
pwad = os.environ.get("DOOMLEGACY_PHOBIA", "")
if not os.path.isfile(binary):
    dltest.skip("SKIP: engine binary not found: " + binary)
if not os.path.isfile(iwad):
    dltest.skip("SKIP: set DOOMLEGACY_IWAD to DOOM2.WAD")
if not os.path.isfile(os.path.join(os.path.dirname(binary), "legacy.wad")):
    dltest.skip("SKIP: legacy.wad missing next to the binary")
wrapper = []
W = dltest.workdir()


def run(tag, extra):
    log = os.path.join(W, tag + ".log")
    if os.path.exists(log):
        os.remove(log)
    env = dltest.environment(W, headless=False, SDL_AUDIODRIVER="dummy", LIBGL_ALWAYS_SOFTWARE=1)
    # Offscreen matches the other OpenGL tests: a desktop GL mode is not always available.
    env["SDL_VIDEODRIVER"] = "offscreen"
    code = dltest.run(wrapper + [binary, "-iwad", os.path.abspath(iwad), "-skill", "3", "-nosound", "-statedump", log,
                          "-dumpevery", "1", "-dumpmaxtic", "330", "-dumpwalk", "120", "-dumpfwd", "40"] + extra,
               cwd=os.path.dirname(binary), limit=200, log=os.path.join(W, tag + ".run"),
               env=env)
    said = dltest.read(os.path.join(W, tag + ".run"))
    if "-opengl" in extra and ("Could not set OpenGL vidmode" in said or not os.path.isfile(log) or not dltest.lines(log)):
        dltest.skip("SKIP: no OpenGL without a screen here")
    if code == 124:
        dltest.fail("run timed out: " + tag)
    return dltest.lines(log)


def player(dump):
    found = []
    for line in dump:
        field = line.split()
        if len(field) > 6 and field[0] == "A" and field[2] == "1":
            found.append((field[1], field[4], field[5], field[6], field[-1]))
    return found


def geometry(dump):
    return re.findall("linehash=[0-9a-f]*", "\n".join(dump))


failed = False


def check(label, extra):
    global failed
    soft, gl = run("soft", extra), run("gl", extra + ["-opengl"])
    if not geometry(soft) or geometry(soft) != geometry(gl):
        print("FAIL %s: linedef geometry differs (%s vs %s)" % (label, geometry(soft), geometry(gl)))
        failed = True
    elif player(soft) != player(gl):
        print("FAIL %s: player trajectory differs between software and OpenGL" % label)
        failed = True
    else:
        print("ok   " + label)


for m in (1, 2, 4, 7, 15):
    check("DOOM2 MAP%d" % m, ["-warp", str(m)])
if os.path.isfile(pwad):
    check("Phobia MAP01", ["-file", os.path.abspath(pwad), "-warp", "1"])
sys.exit(1 if failed else 0)
