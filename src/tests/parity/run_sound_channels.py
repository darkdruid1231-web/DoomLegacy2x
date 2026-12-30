#!/usr/bin/env python3
"""A sound that has come to its end gives its channel back.  There are 16; when the ended ones were
kept, going through the menu used them all up and the player's gun was silent.

Usage: run_sound_channels.py <DOOM1.WAD> <2x dir>
"""
import os

import dltest

MOVES = 24
iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
# not -headless: that never looks after the sounds
keys = ("wait:20 pad:1:on wait:5 pad:1:a wait:5 pad:1:start wait:10 " + "pad:1:dpdown wait:6 " * MOVES +
        "pad:1:start wait:10 pad:1:rt:32767 wait:60 quit")
argv = [dltest.exe(d2), "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-warp", "1", "1",
        "-keys", keys, "+openaldebug", "1"]
code = dltest.run(argv, cwd=T, log=os.path.join(T, "run.log"), limit=90,
                  env=dltest.environment(T, ALSOFT_DRIVERS="null"))
said = dltest.read(os.path.join(T, "run.log"), os.path.join(T, "stdout.txt"))
if "Using OpenAL audio provider" not in said:
    dltest.skip("skipped: no OpenAL")
if code != 0:
    dltest.fail("the game exited with %d\n%s" % (code, said[-3000:]))
started = said.count("OpenAL: Sound:")
# the menu alone makes MOVES; the shots come on top
if started < MOVES + 3:
    dltest.fail("only %d sounds were started" % started)
print("%d sounds started" % started)
