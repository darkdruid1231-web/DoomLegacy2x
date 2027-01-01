#!/usr/bin/env python3
"""Build the bot node graph of one map in 1x and 2x and pass only when they agree.

Usage: run_botnodes_test.py <episode> <map> <DOOM1.WAD> <2x dir>
1x is the recording of it, or a reference build in $DL_1X_DIR (see ref1x.py).
"""
import sys

import dltest
import ref1x

EP, MAP = dltest.arg(1), dltest.arg(2)
iwad, d1, d2 = ref1x.need(dltest.arg(3), dltest.arg(4))
ref1x.need_hook(d1, "DL_BOTNODES")
code, said = dltest.output(dltest.script("run_botnodes_compare.py", iwad, d1, d2, EP, MAP))
print("\n".join(said.splitlines()[-5:]))
if code == 77:
    sys.exit(77)
sys.exit(0 if "bot node graphs agree" in said else 1)
