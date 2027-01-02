#!/usr/bin/env python3
"""-addbottic N must queue "addbot" once the map is running.  A leftover debug guard used to skip
that call unless HX_MV was set.  Needs DOOM1.WAD and legacy.wad; no 1.x binary.

Usage: run_addbottic_test.py <DOOM1.WAD> <2x dir>
"""
import os

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
W = dltest.workdir()
dump = os.path.join(W, "s.txt")
GAME = [dltest.exe(d2), "-headless", "-maxtics", "12", "-statedump", dump, "-addbottic", "5", "-iwad", iwad,
        "-file", dltest.legacy_wad(d2), "-nosound", "-warp", "1"]
dltest.run(GAME, cwd=W, limit=30, env=dltest.environment(W))

players = {int(block.split()[1]): sum(x.startswith("M 1 ") for x in block.splitlines())
           for block in dltest.blocks(dump)}
if not players:
    dltest.fail("no state dump")
if players.get(4, 0) != 1:
    dltest.fail("expected one player before -addbottic, got %s" % players.get(4))
if players.get(12, 0) < 2:
    dltest.fail("-addbottic did not add a bot; players at tic 12 = %s" % players.get(12))
print("addbottic added a bot")

# The game may end while the bot still waits to come into the level.  It used to look at the bot after
# that was deleted; only a build with AddressSanitizer is sure to notice.
for tic in "5", "6", "7":
    ended = dltest.run(GAME + ["-attic", tic, "quit"], cwd=W, limit=30, env=dltest.environment(W))
    if ended != 0:
        dltest.fail("quitting at tic %s, as the bot comes in, ended with %s" % (tic, ended))
print("quitting as a bot comes in is fine")
