#!/usr/bin/env python3
"""1x command-line switches (1x d_main.c:2910 -deh, 3376 -nomonsters): -nomonsters leaves no monsters
on the map, -deh <file> loads a DeHackEd patch (a Zombieman with 300 hit points here).

Usage: run_switches_test.py <DOOM1.WAD> <2x dir>
"""
import os

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
patch = os.path.join(T, "z.deh")
dltest.write(patch, "Patch File for DeHackEd v3.0\nDoom version = 21\nPatch format = 6\n\n"
             "Thing 3 (Zombieman)\nHit points = 300\n")


def run(name, *extra):
    out = os.path.join(T, name)
    argv = [dltest.exe(d2), "-headless", "-maxtics", "3", "-statedump", out, "-iwad", iwad,
            "-file", dltest.legacy_wad(d2), "-warp", "1", "-skill", "4"] + list(extra)
    dltest.run(argv, cwd=T, limit=120, env=dltest.environment(T))
    return dltest.lines(out)


plain = sum(x.startswith("M") for x in run("plain.txt"))
nomon = sum(x.startswith("M") for x in run("nomon.txt", "-nomonsters"))
deh = sum(x.endswith(" 300") for x in run("deh.txt", "-deh", patch))
print("monsters: plain %d, -nomonsters %d; zombiemen with 300 hp under -deh: %d" % (plain, nomon, deh))
if plain <= 20:
    dltest.fail("the plain run has no monsters")
if nomon >= 10:
    dltest.fail("-nomonsters left monsters")
if deh <= 0:
    dltest.fail("-deh did not load the patch")
print("PASS")
