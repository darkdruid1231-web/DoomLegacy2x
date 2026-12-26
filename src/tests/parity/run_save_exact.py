#!/usr/bin/env python3
"""A loaded game must go on exactly as the game that was saved would have: a netgame client that
joins by savegame has to stay in step with the machines that never stopped (docs/NETPLAY.md).

For each map: play without input, save at tic 100, play on; then load and compare tic by tic.

Usage: run_save_exact.py <DOOM1.WAD> <dir with doomlegacy and legacy.wad>
DL_MAPS="11 15 19" picks the maps, DL_ARGS adds switches.
Exits 77 when the WAD or the binary is not there.
"""
import os
import sys

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()


def path(name):
    return os.path.join(T, name)


def run(args, log):
    argv = [dltest.exe(d2), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(d2)]
    argv += os.environ.get("DL_ARGS", "").split() + args
    dltest.run(argv, cwd=T, log=path(log), limit=90, env=dltest.environment(T))


for level in (os.environ.get("DL_MAPS") or "11 15 19").split():
    for name in ("saved.txt", "loaded.txt"):
        if os.path.exists(path(name)):
            os.remove(path(name))
    run(["-warp", level, "-skill", "4", "-netpace", "3", "-statedump", path("saved.txt"),
         "-attic", "100", "save 1 test", "-maxtics", "600"], "save.log")
    run(["-loadgame", "1", "-statedump", path("loaded.txt"), "-maxtics", "400"], "load.log")
    saved, loaded = dltest.blocks(path("saved.txt")), dltest.blocks(path("loaded.txt"))
    problem = None
    if len(loaded) < 400:
        problem = "map %s: the loaded game ran %d tics" % (level, len(loaded))
    else:
        for i in range(400):
            then = saved[100 + i] if 100 + i < len(saved) else ""
            if loaded[i] != then:
                problem = "map %s differs %d tics after loading\nsaved:\n%sloaded:\n%s" % (
                    level, i + 1, then, loaded[i])
                break
    if problem:
        print("FAIL: " + problem)
        dltest.tail(path("load.log"), 5)
        sys.exit(1)
    print("map %s: 400 tics identical after loading" % level)
print("PASS")
