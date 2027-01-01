#!/usr/bin/env python3
"""Build the bot node graph of E<ep>M<map> in 1x (reference build with ref1x.patch) and in headless
2x, then compare the two graphs (node positions, links, costs).

Usage: run_botnodes_compare.py <DOOM1.WAD> <1x dir (doomlegacy + 1x legacy.wad)> <2x dir> [episode=1] [map=1]
"""
import os
import sys
import tempfile

import dltest
import ref1x

iwad, d1, d2 = [os.path.abspath(dltest.arg(i)) for i in (1, 2, 3)]
ref1x.need_hook(d1, "DL_BOTNODES")
EP, MAP = int(dltest.arg(4, "1")), int(dltest.arg(5, "1"))
W = dltest.workdir(keep=tempfile.mkdtemp())


def path(name):
    return os.path.join(W, name)


config = ref1x.empty_config(W)
dltest.run([dltest.exe(d1), "-iwad", iwad, "-nosound", "-warp", EP, MAP, "+exec", config], cwd=d1, limit=120,
           env=ref1x.env(DL_BOTNODES=path("n1.txt"), DL_STATEDUMP=path("s1.txt"), DL_MAXTICS=3))
# 2x -warp takes the mapinfo map number (ep*10+map)
dltest.run([dltest.exe(d2), "-headless", "-maxtics", "3", "-statedump", "s2.txt", "-botnodes", "n2.txt",
            "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-nosound", "-warp", EP * 10 + MAP],
           cwd=W, limit=120, env=dltest.environment(headless=False))
print("node dumps in", W)
code, said = dltest.output(dltest.script("compare_botnodes.py", path("n1.txt"), path("n2.txt"), *sys.argv[6:]))
print(said, end="")
sys.exit(code)
