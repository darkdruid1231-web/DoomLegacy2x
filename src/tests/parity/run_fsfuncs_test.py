#!/usr/bin/env python3
"""System test: an FS script in a real map calls player and object functions (armor, frags, colour, mapthings, checkcvar, testlocation, get/setobjproperty, healobj, objstate); the printed results
must equal what 1x prints for the same script (1x t_func.c:698, 790, 940).
usage: run_fsfuncs_test.py <DOOM1.WAD> <2x dir with doomlegacy and legacy.wad>
Exit 77 (ctest SKIP) when the WAD or the binary is missing.
"""
import os
import sys

import dltest

EXPECT = """\
T armor set=150
T armor get=150
T armor low=50
T frag1=1
T frag2=2
T frag absent=0
T color set=3
T color get=3
T clocktic running=1
T things=1
T cvar none=[]
T setcorona ok
T testloc=1
T prop get=20
T prop set=50
T heal=50
T heal arg=7
T state=1
T end
""".splitlines()

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
W = dltest.workdir()
pwad = os.path.join(W, "f.wad")
if dltest.run(dltest.script("mk_fsfuncs_wad.py", iwad, 148, pwad), log=os.path.join(W, "mk.log")) != 0:
    dltest.fail("no test map\n" + dltest.read(os.path.join(W, "mk.log")))
dltest.run([dltest.exe(d2), "-headless", "-maxtics", "5", "-iwad", iwad, "-file", dltest.legacy_wad(d2), pwad,
            "-nosound", "-warp", "1"], cwd=W, limit=60, env=dltest.environment(W))
got = [x for x in dltest.lines(os.path.join(W, "stdout.txt"), os.path.join(W, "stderr.txt"))
       if x.startswith("T ") and x[2:3].islower()]
if got != EXPECT:
    print("FAIL: expected:\n%s\ngot:\n%s" % ("\n".join(EXPECT), "\n".join(got)))
    sys.exit(1)
print("PASS")
