#!/usr/bin/env python3
"""Run the FS patrol map in 1x (reference build) and 2x, then compare the script output.

Usage: run_patrol_compare.py <DOOM1.WAD> <1x dir with legacy.wad> <2x dir with legacy.wad and doomlegacy>
Needs an X display (Xvfb) because both engines open a window.  The 1x binary must echo console
text to stdout (the reference build patches GenPrintf_va in console.c to do so).
"""
import os
import re
import sys
import tempfile

import dltest
import ref1x

iwad, d1, d2 = [os.path.abspath(dltest.arg(i)) for i in (1, 2, 3)]
W = dltest.workdir(keep=tempfile.mkdtemp())


def path(name):
    return os.path.join(W, name)


for actor_type, name in ((147, "p1.wad"), (148, "p2.wad")):
    if dltest.run(dltest.script("mk_patrol_wad.py", iwad, actor_type, path(name)), log=path("mk.log")) != 0:
        dltest.fail("no test map\n" + dltest.read(path("mk.log")))
config = ref1x.empty_config(W)
dltest.run([dltest.exe(d1), "-iwad", iwad, "-file", path("p1.wad"), "-nosound", "-warp", "1", "1", "+exec", config],
           cwd=d1, log=path("o1.log"), limit=45, env=ref1x.env())
dltest.run([dltest.exe(d2), "-iwad", iwad, "-file", dltest.legacy_wad(d2), "p2.wad", "-nosound", "-warp", "1",
            "+exec", "x.cfg"], cwd=W, log=path("o2.log"), limit=45, env=ref1x.env())


def events(name):
    text = re.sub("\x1b\\[[0-9;]*m", "", dltest.read(path(name)))
    return [x[:120] for x in text.splitlines() if any(w in x for w in ("TOUCH", "spawned", "weapons", "after give"))]


first, second = events("o1.log"), events("stdout.txt")


def shape(found):
    """The touch tic numbers legitimately differ (random numbers, tic base), so compare the shape."""
    return [re.sub(" t=[0-9]*", "", x) for x in found[:9]]


if shape(first) != shape(second):
    print("1x:\n%s\n2x:\n%s" % ("\n".join(shape(first)), "\n".join(shape(second))))
    print("PATROL PARITY FAILED")
    sys.exit(1)
print("PATROL PARITY OK (same event sequence)")
for label, found in (("1x", first), ("2x", second)):
    print("tics %s:" % label)
    print(" ".join(re.findall("t=[0-9]*", "\n".join(found))))
