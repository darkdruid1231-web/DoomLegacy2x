#!/usr/bin/env python3
"""A controller chooses and uses what a player carries, in Heretic.

Usage: run_pad_items.py <heretic.wad> <2.x build dir>
"""
import os
import re

import dltest

iwad, build = dltest.need_game(dltest.arg(1), dltest.arg(2), "skipped: no heretic.wad or binary")
T = dltest.workdir()
# torches and chaos devices, which can be used one after another; the cheat has no pickup to hide
KEYS = ("wait:20 pad:1:on wait:5 pad:1:a wait:5 type:gimmef5 wait:5 type:gimmej3 wait:30 look "
        "pad:1:dpdown wait:9 look "                                   # a torch
        "pad:1:dpright wait:5 pad:1:dpright wait:9 look "             # opens the bar, then one to the right
        "pad:1:dpdown wait:9 look pad:1:dpdown wait:9 look "          # closes it, then a device
        # one more button, chosen by hand; the keyboard has always done it
        "do:player=0=button_l4=itemuse wait:5 pad:1:paddle2 wait:9 look enter wait:9 look quit")
log = os.path.join(T, "run.log")
code = dltest.run([dltest.exe(build), "-headless", "-nosound", "-nomonsters", "-iwad", iwad, "-file",
                   dltest.legacy_wad(build), "-warp", "1", "1", "-maxtics", "1500", "-keys", KEYS], cwd=T, log=log,
                  limit=60, env=dltest.environment(home=T, SteamDeck=0))
said = dltest.read(log, os.path.join(T, "stdout.txt"))
if code != 0:
    dltest.fail("the game exited with %d\n%s" % (code, said[-3000:]))
looks = [re.findall(r"(\d+)(\*?) of item \d+", x) for x in said.splitlines() if x.startswith("KEY look")]
now = [" ".join(n + star for n, star in x) for x in looks]
print(now)
if now[:-1] != ["5* 3", "4* 3", "4 3*", "4 3*", "4 2*", "4 1*"] or now[-1] not in ("4", "4*"):
    dltest.fail("not what the buttons should leave\n" + "\n".join(x for x in said.splitlines() if x.startswith("KEY")))
print("PASS")
