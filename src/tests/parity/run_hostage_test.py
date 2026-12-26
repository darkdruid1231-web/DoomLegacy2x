#!/usr/bin/env python3
"""Smoke test of the hostage map variation (#90, 1x ENABLE_HOSTAGE).

Starts E1M1 headless with add_hostage and each hostage_action for 300 tics and passes when the run
ends normally (hostage spawn, actor registration and the Look/Follow/Flee actions did not crash).

Usage: run_hostage_test.py <DOOM1.WAD> <2x dir>
"""
import os
import sys

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2), "skipped: provide DOOM1.WAD")
W = dltest.workdir()
for action in range(4):
    out = os.path.join(W, "dump%d.txt" % action)
    code = dltest.run([dltest.exe(d2), "-headless", "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-nosound",
                       "-warp", "11", "+add_hostage", "10", "+hostage_action", action, "-maxtics", "300",
                       "-statedump", out], cwd=W, limit=120, env=dltest.environment(W))
    if code != 0 or not any(x.startswith("T 300 ") for x in dltest.lines(out)):
        print("hostage_action %d: rc=%d, run did not finish" % (action, code))
        sys.exit(1)
print("hostage smoke test passed")
