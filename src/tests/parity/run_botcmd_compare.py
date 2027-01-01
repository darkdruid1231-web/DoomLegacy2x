#!/usr/bin/env python3
"""Bot ticcmd parity: E1M1 with items and no monsters (mk_bot_wad.py), coop, a bot added at tic 5;
compare the ticcmd the bot builds each tic (1x DL_CMDDUMP, 2x -cmddump).

Usage: run_botcmd_compare.py <DOOM1.WAD> <1x dir> <2x dir> [tics=400]
"""
import os
import sys
import tempfile

import dltest
import ref1x

iwad, d1, d2 = ref1x.directories()
N = dltest.arg(4, "400")
W = dltest.workdir(keep=tempfile.mkdtemp())


def path(name):
    return os.path.join(W, name)


if dltest.run(dltest.script("mk_bot_wad.py", iwad, path("b.wad")), log=path("mk.log")) != 0:
    dltest.fail("no test map\n" + dltest.read(path("mk.log")))
config = ref1x.empty_config(W)
ref1x.play("botcmd-" + (os.environ.get("BOT_SCENARIO") or "pickups"), d1, iwad,
           ["-file", path("b.wad"), "-nosound", "-warp", "1", "1", "+exec", config], cwd=W, limit=120,
           hooks={"DL_ADDBOT_TIC": 6, "DL_MAXTICS": N},
           outputs={"DL_CMDDUMP": path("c1.txt"), "DL_LOOKDUMP": path("k1.txt"), "DL_STATEDUMP": path("s1.txt")})
dltest.run([dltest.exe(d2), "-headless", "-maxtics", N, "-statedump", "s2.txt", "-cmddump", "c2.txt",
            "-lookdump", "k2.txt", "-stalecost", "-addbottic", "5", "-iwad", iwad, "-file", dltest.legacy_wad(d2),
            "b.wad", "-nosound", "-warp", "1"], cwd=W, limit=120, env=dltest.environment(headless=False))
print("dumps in", W)


def first_tic(name):
    found = dltest.lines(path(name))
    if not found:
        dltest.fail("no " + name)
    return int(found[0].split()[1])


# the bot may start a tic later in one engine: align the 2x tics with the first look
SHIFT = first_tic("k1.txt") - first_tic("k2.txt")
print("2x tics shifted by", SHIFT)
_, said = dltest.output(dltest.script("compare_cmds.py", "--shift", SHIFT, "--look", path("k1.txt"), path("k2.txt")))
print(said, end="")
code, said = dltest.output(dltest.script("compare_cmds.py", "--shift", SHIFT, path("c1.txt"), path("c2.txt")))
print(said, end="")
sys.exit(code)
