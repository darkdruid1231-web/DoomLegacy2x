#!/usr/bin/env python3
"""System test: an FS script in a real map calls objflag2/objeflag/lineflag; the printed results
must show that each function edits its own flag word (1x t_func.c:1749, 1795, 3838).
usage: run_fsflags_test.py <DOOM1.WAD> <2x dir with doomlegacy and legacy.wad>
Exit 77 (ctest SKIP) when the WAD or the binary is missing.
"""
import os
import sys

import dltest

EXPECT = """\
T flags2 set=1
T flags2 get=1
T eflags untouched=0
T eflags set=1
T flags2 untouched=0
T flags2 clear=0
T flags2 range=0
T line set=8192
T line clear=0
T end
""".splitlines()

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
W = dltest.workdir()
pwad = os.path.join(W, "f.wad")
if dltest.run(dltest.script("mk_flags_wad.py", iwad, 148, pwad), log=os.path.join(W, "mk.log")) != 0:
    dltest.fail("no test map\n" + dltest.read(os.path.join(W, "mk.log")))
dltest.run([dltest.exe(d2), "-headless", "-maxtics", "5", "-iwad", iwad, "-file", dltest.legacy_wad(d2), pwad,
            "-nosound", "-warp", "1"], cwd=W, limit=60, env=dltest.environment(W))
got = [x for x in dltest.lines(os.path.join(W, "stdout.txt"), os.path.join(W, "stderr.txt"))
       if x.startswith("T ") and x[2:3].islower()]
if got != EXPECT:
    print("FAIL: expected:\n%s\ngot:\n%s" % ("\n".join(EXPECT), "\n".join(got)))
    sys.exit(1)
print("PASS")
