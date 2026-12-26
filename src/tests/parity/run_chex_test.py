#!/usr/bin/env python3
"""Chex Quest end to end: the iwad is recognised (by its lumps, whatever the file name), and the
map names, the one episode and the end of the game after E1M5 are Chex Quest's.

Usage: run_chex_test.py <chex.wad> <2x dir>
1x reference: d_main.c GDESC_chex1, p_chex.c Chex1_PatchEngine (HUSTR_E1M*), m_menu.c
(episode names), g_game.c (the original ends at E1M5, "!modifiedgame").
"""
import os
import sys

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2), "skipped: no chex.wad or binary")
T = dltest.workdir()
info = os.path.join(T, "mi.txt")
# a PWAD, the game is then modified
pwad = os.path.join(T, "p.wad")
dltest.wad(pwad, [("UMAPINFO", 'map E7M7 { levelname = "no map" }')])


def run(warp, *extra):
    argv = [dltest.exe(d2), "-headless", "-iwad", iwad, "-file", dltest.legacy_wad(d2)] + list(extra)
    argv += ["-nosound", "-warp", warp, "-maxtics", "3", "-mapinfodump", info]
    if dltest.run(argv, cwd=T, limit=120, env=dltest.environment(T)) != 0:
        print("run failed:", warp, *extra)
        sys.exit(1)


def expect(line):
    if line not in dltest.lines(info):
        print("missing '%s' in:" % line)
        print(dltest.read(info))
        sys.exit(1)


run("11")
expect("nicename E1M1: Landing Zone")
expect("nextlevel 12")
expect("episode 1 E1M1 | Rescue on Baziok | ")
if sum(x.startswith("episode ") for x in dltest.lines(info)) != 1:
    print("more than one episode")
    print(dltest.read(info))
    sys.exit(1)

run("15")
expect("nicename E1M5: Caverns of Bazoik")
expect("nextlevel 16")
expect("exitnormal -1")  # the original game ends here
expect("exitsecret -1")

run("15", "+deathmatch", "1")
expect("exitnormal 16")  # not in deathmatch: 1x G_DoCompleted goes on to E1M6

run("15", "-file", pwad)
expect("exitnormal 16")  # with a PWAD the game goes on

run("11")
expect("exitnormal 12")
print("chex ok")
