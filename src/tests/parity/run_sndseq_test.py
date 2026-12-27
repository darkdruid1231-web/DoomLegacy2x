#!/usr/bin/env python3
"""Sound sequences are only sound: one with random delays and volumes (SNDSEQ delayrand,
volumerand) must not draw on the game's random numbers, which would make the game depend on what
is audible (vanilla Hexen sn_sonix.c uses M_Random).

The title demo is played twice with sound, the second time with doors and lifts whose sequences
are random ones; the game must come out the same.

Usage: run_sndseq_test.py <DOOM1.WAD> <2x dir>
"""
import os

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
seq = "".join(":%s %d\n  volumerand 1 90\n  play door/start\n  delayrand 1 5\n  play door/stop\n"
              "  delayrand 1 5\nend\n\n" % (name, number)
              for name, number in (("Plat", 0), ("Door", 10), ("Floor", 100), ("Ceiling", 101)))
pwad = os.path.join(T, "seq.wad")
dltest.wad(pwad, [("SNDSEQ", seq)])


def run(name, *extra):
    dump = os.path.join(T, name + ".txt")
    home = os.path.join(T, name)
    os.makedirs(home)
    argv = [dltest.exe(d2), "-headless", "-maxtics", "1500", "-statedump", dump, "-iwad", iwad,
            "-file", dltest.legacy_wad(d2)] + list(extra) + ["-playdemo", "demo1"]
    code = dltest.run(argv, cwd=home, log=os.path.join(home, "run.log"), limit=200,
                      env=dltest.environment(home))
    found = dltest.blocks(dump)
    if len(found) < 1500:
        dltest.fail("%s: the demo did not run (%d): %s" % (name, code, dltest.read(os.path.join(home, "stdout.txt"))[-2000:]))
    return found


plain = run("plain")
random = run("random", "-file", pwad)
for i, (a, b) in enumerate(zip(plain, random)):
    if a != b:
        dltest.fail("the game changes with the sound sequences at block %d: %s / %s"
                    % (i, a.split("\n")[0], b.split("\n")[0]))
print("PASS")
