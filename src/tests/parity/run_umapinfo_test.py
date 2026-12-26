#!/usr/bin/env python3
"""UMAPINFO end to end: a PWAD with a UMAPINFO lump changes the MapInfo of E1M1 and the episodes.

Usage: run_umapinfo_test.py <DOOM1.WAD> <2x dir>
1x reference: umapinfo.c UMI_Load_LevelInfo (author, music, skytexture, exitpic, partime)
and G_Do_umapinfo (next, endgame).
"""
import os
import sys

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
info = os.path.join(T, "mi.txt")
a, b = os.path.join(T, "a.wad"), os.path.join(T, "b.wad")
dltest.wad(a, [("UMAPINFO", '''
map E1M1
{
  levelname = "Test Hangar"
  author = "Tester"
  skytexture = "SKY3"
  music = "D_E1M3"
  exitpic = "INTERPIC"
  levelpic = "WILV01"
  partime = 5
  next = "E1M3"
  nextsecret = "E1M9"
}
map E1M5 { nextsecret = "E1M2" } 
map E7M7 { levelname = "not a map of this wad" }
''')])
dltest.wad(b, [("UMAPINFO", '''
map E1M1
{
  label = clear
  levelname = "No Label"
  endgame = true
  episode = clear
}
map E1M2 { episode = "M_NEW1", "New One", "n" }
''')])


# what the game calls things by itself: Freedoom, which stands in for Doom in CI, has its own names
with open(iwad, "rb") as f:
    freedoom = b"FREEDOOM" in f.read()
FIRST_MAP = "Outer Prison" if freedoom else "Hangar"
FOURTH_EPISODE = "Double Impact" if freedoom else "Thy Flesh Consumed"
EPISODE_4 = "episode 4 E4M1 | %s | M_EPI4" % FOURTH_EPISODE


def run(*extra):
    argv = [dltest.exe(d2), "-headless", "-iwad", iwad, "-file", dltest.legacy_wad(d2)] + list(extra)
    argv += ["-nosound", "-warp", "11", "-maxtics", "3", "-mapinfodump", info]
    if dltest.run(argv, cwd=T, limit=120, env=dltest.environment(T)) != 0:
        print("run failed:", *extra)
        sys.exit(1)


def expect(line):
    if line not in dltest.lines(info):
        print("missing '%s' in:" % line)
        print(dltest.read(info))
        sys.exit(1)


run()
expect("nicename E1M1: " + FIRST_MAP)
expect("nextlevel 12")
expect("secretlevel 19")
expect(EPISODE_4)

run("-file", a)
expect("nicename E1M1: Test Hangar")  # the default label is the map name
expect("author Tester")
expect("sky1 SKY3")
expect("music D_E1M3")
expect("interpic INTERPIC")
expect("namepic WILV01")
expect("partime 5")
expect("nextlevel 13")
expect("secretlevel 19")  # E1M9 is a number that exists, 1x does not check either
expect(EPISODE_4)

# the later file wins, endgame ends the game after the map and has priority over next
run("-file", a, "-file", b)
expect("nicename No Label")
expect("nextlevel -1")
expect("secretlevel -1")
expect("author Tester")
expect("episode 1 E1M1 | New One | M_NEW1")

# UMAPINFO also wins over the level names and par times of a DeHackEd patch (Freedoom has one inside)
patch = os.path.join(T, "names.deh")
dltest.write(patch, "Patch File for DeHackEd v3.0\nDoom version = 21\nPatch format = 6\n\n"
             "[STRINGS]\nHUSTR_E1M1 = E1M1: From The Patch\n\n[PARS]\npar 1 1 99\n")
run("-deh", patch)
expect("nicename E1M1: From The Patch")
expect("partime 99")
run("-deh", patch, "-file", a)
expect("nicename E1M1: Test Hangar")
expect("partime 5")

print("umapinfo test passed")
