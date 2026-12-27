#!/usr/bin/env python3
"""With sound off (-nosound, or no audio device) the sounds are still known by name and number:
nothing reports "Sound ID n not found!" on the screen as the game plays.

Usage: run_nosound_test.py <DOOM1.WAD> <2x dir>
"""
import os

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
dump = os.path.join(T, "dump.txt")
# the title demo has doors, monsters and gunfire within its first seconds
argv = [dltest.exe(d2), "-headless", "-nosound", "-maxtics", "700", "-statedump", dump, "-iwad", iwad,
        "-file", dltest.legacy_wad(d2), "-playdemo", "demo1"]
code = dltest.run(argv, cwd=T, log=os.path.join(T, "run.log"), limit=120, env=dltest.environment(T))
said = dltest.read(os.path.join(T, "run.log"), os.path.join(T, "stdout.txt"))
if len(dltest.blocks(dump)) < 700:
    dltest.fail("the demo did not run (%d): %s" % (code, said[-2000:]))
missing = [x for x in said.splitlines() if "not found!" in x and "Sound ID" in x]
if missing:
    dltest.fail("%d sounds not found, first: %s" % (len(missing), missing[0]))
print("PASS")
