#!/usr/bin/env python3
"""Doors that open at the line open whatever their tag is, and without one:  run_doors.py <iwad> <build>"""
import os

import dltest

iwad, build = dltest.need_game(dltest.arg(1), dltest.arg(2))
work = dltest.workdir()
first = "E1M1" if b"E1M1\0" in open(iwad, "rb").read() else "MAP01"
wad = os.path.join(work, "doors.wad")
if dltest.run(dltest.script("mk_doors_wad.py", wad, first)) != 0:
    dltest.fail("no map with doors")
for level, what in ((1, "type 1 with a tag"), (2, "generalized without a tag")):
    dump, home = os.path.join(work, "dump%d.txt" % level), os.path.join(work, "home")
    os.makedirs(home, exist_ok=True)
    warp = ["1", str(level)] if first == "E1M1" else [str(level)]
    keys = ("wait:20 pad:1:on wait:5 pad:1:a wait:3 pad:1:ly:-32768 wait:60 "
            "pad:1:+a wait:6 pad:1:-a wait:200 quit")
    code = dltest.run([dltest.exe(build), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(build), wad,
                       "-warp"] + warp + ["-nomonsters", "-statedump", dump, "-maxtics", "8000", "-keys", keys],
                      cwd=work, log=os.path.join(work, "log.txt"), limit=60, env=dltest.environment(home))
    if code != 0:
        dltest.fail("the game ended with %d" % code)
    far = max(float(line.split()[2]) for line in open(dump) if line.startswith("M 1 "))
    if far < 400:
        dltest.fail("%s: the door stayed shut, player 1 came to x %d" % (what, far))
    print("%s: walked through to x %d" % (what, far))
print("PASS")
