#!/usr/bin/env python3
""""-server N" must win over the wait_players that an earlier run left in the config file.

Usage: run_wait_players.py <DOOM1.WAD> <dir with doomlegacy and legacy.wad>
Exits 77 when the WAD or the binary is not there.
"""
import os
import sys

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
PORT = int(os.environ.get("DL_TEST_PORT") or 29000 + os.getpid() % 1000)
log = os.path.join(T, "log")

# nobody connects, so the server waits until the time is up
for n in (3, 2):
    dltest.run([dltest.exe(d2), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(d2),
                "-dedicated", "-server", n, "-port", PORT, "-warp", "11"],
               cwd=T, log=log, limit=5, env=dltest.environment(T))
    if "Waiting for players: %d," % n not in dltest.read(log):
        print("FAIL: -server %d:" % n)
        print("\n".join(x for x in dltest.lines(log) if "Waiting for players" in x))
        sys.exit(1)
print("PASS")
