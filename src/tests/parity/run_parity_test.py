#!/usr/bin/env python3
"""Run one parity scenario and pass only when the 1x and 2x dumps agree.

Usage: run_parity_test.py <patrol|combat|mbf> <tics> <DOOM1.WAD> <2x dir>
Needs a 1x reference build (see README.md) in $DL_1X_DIR and an X server for it ($DISPLAY, or
Xvfb :77).  Exit 77 (ctest SKIP) when any of these is missing.
"""
import os
import sys

import dltest
import ref1x

scenario, tics = dltest.arg(1), dltest.arg(2)
iwad, d1, d2 = ref1x.need(dltest.arg(3), dltest.arg(4))
code, said = dltest.output(dltest.script("run_state_compare.py", iwad, d1, d2, tics, "--tol", "1.0"),
                           env=dict(os.environ, SCENARIO=scenario))
print("\n".join(said.splitlines()[-5:]))
sys.exit(0 if "dumps agree over" in said else 1)
