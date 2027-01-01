#!/usr/bin/env python3
"""Run a test map for N tics in 1x (reference build with ref1x.patch) and in headless 2x, then
report the first tic where the state dumps diverge.
SCENARIO=patrol (default) or combat or mbf selects mk_<scenario>_wad.py.

Usage: run_state_compare.py <DOOM1.WAD> <1x dir (doomlegacy + 1x legacy.wad)> <2x dir> [tics=300] [compare opts]
"""
import os
import sys
import tempfile

import dltest
import ref1x

iwad, d1, d2 = ref1x.directories()
N = dltest.arg(4, "300")
options = sys.argv[5:]
scenario = os.environ.get("SCENARIO") or "patrol"
# the directory stays: the dumps are there to be read
W = dltest.workdir(keep=tempfile.mkdtemp())


def path(name):
    return os.path.join(W, name)


for actor_type, name in ((147, "p1.wad"), (148, "p2.wad")):
    if dltest.run(dltest.script("mk_%s_wad.py" % scenario, iwad, actor_type, path(name)), log=path("mk.log")) != 0:
        dltest.fail("no test map\n" + dltest.read(path("mk.log")))
config = ref1x.empty_config(W)
name = "-".join([scenario, os.environ.get("MBF_ONLY", "").replace(",", ""), N]).replace("--", "-")
ref1x.play(name, d1, iwad, ["-file", path("p1.wad"), "-nosound", "-warp", "1", "1", "+exec", config],
           cwd=W, limit=120, hooks={"DL_MAXTICS": N}, outputs={"DL_STATEDUMP": path("s1.txt")})
dltest.run([dltest.exe(d2), "-headless", "-maxtics", N, "-statedump", "s2.txt", "-iwad", iwad,
            "-file", dltest.legacy_wad(d2), "p2.wad", "-nosound", "-warp", "1"],
           cwd=W, limit=120, env=dltest.environment(headless=False))
print("state dumps in", W)
code, said = dltest.output(dltest.script("compare_dumps.py", path("s1.txt"), path("s2.txt"), *options))
print(said, end="")
sys.exit(code)
