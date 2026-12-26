#!/usr/bin/env python3
"""Which P_Random calls differ at one tic?  Prints vanilla (left) and 2.x (right) callers side by
side.  Use it after run_raven_synth_test.py / run_hexen_synth_test.py reports "RNG diverges at tic N"
(run those with KEEP_DIR=<dir> so demo.wad is kept).  Linux only (setarch, addr2line).

usage: raven_callers.py <heretic|hexen> <2x build dir> <KEEP_DIR> <tic> [extra args for both engines, e.g. -deathmatch]
  DL_HERETIC_WAD / DL_HEXEN_WAD    the IWAD
  DL_CHOCOLATE_HERETIC / _HEXEN    chocolate built with chocolate_raven_dump.patch AND
                                   chocolate_raven_rng_callers.patch (and not stripped: the names
                                   come from addr2line on its symbols)
The tic is the 2.x label (vanilla leveltime+1).  Left column: vanilla index and function.  Right:
2.x index and function.  A line that is only on one side is the extra or missing roll; read the
function names around it.
"""
import os
import re
import sys

import dltest

GAME, d2, W, T = dltest.arg(1), os.path.abspath(dltest.arg(2)), os.path.abspath(dltest.arg(3)), int(dltest.arg(4))
extra = sys.argv[5:]
name = "HERETIC" if GAME == "heretic" else "HEXEN"
iwad = os.path.abspath(os.environ.get("DL_%s_WAD" % name, ""))
chocolate = os.path.abspath(os.environ.get("DL_CHOCOLATE_" + name, ""))
if not os.path.isfile(os.path.join(W, "demo.wad")):
    print("no %s/demo.wad (run the synth test with KEEP_DIR=%s)" % (W, W))
    sys.exit(1)
# chocolate is a PIE: with ASLR off the executable loads at 0x555555554000, so the printed return
# address minus that is a file offset addr2line understands
BASE = 0x555555554000
_, said = dltest.output(["setarch", "-R", chocolate, "-iwad", iwad, "-file", "demo.wad", "-nosound", "-nomusic",
                         "-demoextend"] + extra + ["-timedemo", "XDEMO"], cwd=W, limit=300,
                        env=dltest.environment(W, HX_W=T))
vanilla = []
for line in said.splitlines():
    if line.startswith("RC"):
        _, _, address, index = line.split()[:4]
        _, found = dltest.output(["addr2line", "-f", "-e", chocolate, "0x%x" % (int(address, 0) - BASE)])
        vanilla.append("%s %s" % (index.replace("idx=", "", 1), (found.splitlines() or ["?"])[0]))
dltest.run([dltest.exe(d2), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(d2),
            "-file", "demo.wad", "-maxtics", T + 2, "-statedump", os.path.join(W, "callers_2x_dump.txt"),
            "-demoextend"] + extra + ["-tracedemo", "%d:%d" % (T, T), "-tracefile", os.path.join(W, "callers_2x.tr"),
                                      "-tracemonsters", "-playdemo", "XDEMO"],
           cwd=W, limit=300, env=dltest.environment(W, headless=False))
two = []
for line in dltest.lines(os.path.join(W, "callers_2x.tr")):
    field = line.split()
    if line.startswith("RNG") and len(field) >= 5:
        two.append(re.sub(r"\(.*|\+0x.*", "", "%s %s" % (field[2], field[4])))
width = max([len(x) for x in vanilla] + [0])
for i in range(max(len(vanilla), len(two))):
    print("%-*s  %s" % (width, vanilla[i] if i < len(vanilla) else "", two[i] if i < len(two) else ""))
