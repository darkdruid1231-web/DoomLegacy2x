#!/usr/bin/env python3
"""The ticcmds of a bot built by 1x B_BuildTiccmd and 2x ACBot::BuildTiccmd must agree.

Usage: run_botcmd_test.py <DOOM1.WAD> <2x dir> [tics]
1x is the recording of it, or a reference build in $DL_1X_DIR (see ref1x.py).
"""
import os
import sys

import dltest
import ref1x

iwad, d1, d2 = ref1x.need(dltest.arg(1), dltest.arg(2))
ref1x.need_hook(d1, "DL_LOOKDUMP")
ref1x.need_hook(d1, "DL_CMDDUMP")
TICS = dltest.arg(3, "300")
# The 1x reference build is occasionally non-deterministic (its bot may start a tic late): a real
# difference shows in every run, so allow DL_TRIES (default 1) runs.
said = ""
for attempt in range(int(os.environ.get("DL_TRIES") or 1)):
    code, said = dltest.output(dltest.script("run_botcmd_compare.py", iwad, d1, d2, TICS))
    if "bot ticcmds agree" in said or not ref1x.live(d1):
        break
print("\n".join(said.splitlines()[-5:]))
if code == dltest.SKIP:
    sys.exit(code)
sys.exit(0 if "bot ticcmds agree" in said else 1)
