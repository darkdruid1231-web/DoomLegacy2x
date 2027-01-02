#!/usr/bin/env python3
"""Replay the stock demo DEMO<k> in 1x (reference build with ref1x.patch) and in headless 2x for N
tics and require identical state dumps (player position, monsters, RNG index).
1x plays them by its own rules, which 2x does with -legacydemo; run_vanilla_demo_test.py compares with vanilla.

Usage: run_demo_test.py <DOOM1.WAD> <2x dir> [demo=1] [tics=730]   (1x: see ref1x.py)
"""
import os
import struct
import sys

import dltest
import ref1x

iwad, d1, d2 = ref1x.need(dltest.arg(1), dltest.arg(2))
K, N = dltest.arg(3, "1"), dltest.arg(4, "730")
W = dltest.workdir()


def path(name):
    return os.path.join(W, name)


with open(iwad, "rb") as f:
    data = f.read()
count, offset = struct.unpack_from("<ii", data, 4)
for i in range(count):
    position, size, name = struct.unpack_from("<ii8s", data, offset + 16 * i)
    if name.rstrip(b"\0") == b"DEMO" + K.encode():
        dltest.write(path("demo%s.lmp" % K), data[position:position + size])
        break
else:
    dltest.skip("skipped: the IWAD has no DEMO" + K)

# -timedemo -nodraw runs 1x as fast as it can and skips the draw.  -playdemo on that build spawns
# an extra voodoo doll at the origin on a later respawn; -timedemo does not, and that is the run
# 2x matches.  DEMO1 is 5025 tics.
ref1x.play("%s-demo%s" % (os.path.splitext(os.path.basename(iwad))[0].lower(), K), d1, iwad,
           ["-file", ref1x.LEGACY, "-nosound", "-nodraw", "-timedemo", "demo" + K], cwd=W, limit=240,
           hooks={"DL_MAXTICS": N}, outputs={"DL_STATEDUMP": path("s1.txt")})
dltest.run([dltest.exe(d2), "-headless", "-maxtics", N, "-statedump", "s2.txt", "-iwad", iwad,
            "-file", dltest.legacy_wad(d2), "-nosound", "-legacydemo", "-playdemo", "demo" + K],
           cwd=W, limit=240, env=dltest.environment(headless=False))
if not (dltest.read(path("s1.txt")) and dltest.read(path("s2.txt"))):
    dltest.fail("missing dump")
compare = dltest.script("compare_dumps.py", path("s1.txt"), path("s2.txt"))
# doom2.wad DEMO3 first life matches; the second life is a 1.48.18 zone leftover
# (src/docs/REMAINING_GAPS.md). Do not emulate that bug.
if os.path.basename(iwad).lower() == "doom2.wad" and K == "3":
    compare += ["--known-from-segment", "2"]
code, said = dltest.output(compare)
print(said, end="")
sys.exit(code)
