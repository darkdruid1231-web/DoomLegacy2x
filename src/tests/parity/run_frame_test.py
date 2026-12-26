#!/usr/bin/env python3
"""One frame, 1.48.18 vs 2.x.  Exit 77 when the iwad, the 1x binary, or (for gl) a display is missing.

Usage: run_frame_test.py <scene> <DOOM1.WAD> <2x dir> <common/wads dir> [soft|gl]
1x reference build (doomlegacy + legacy.wad): $DL_1X_DIR
"""
import os
import shutil
import subprocess
import sys

import dltest

scene, iwad, d2, wads = [dltest.arg(i) for i in (1, 2, 3, 4)]
renderer = dltest.arg(5, "soft")
d1 = os.environ.get("DL_1X_DIR", "")
if not (d1 and os.path.isfile(dltest.exe(d1)) and os.path.isfile(dltest.legacy_wad(d1)) and os.path.isfile(iwad)
        and os.path.isfile(dltest.exe(d2)) and os.path.isfile(dltest.legacy_wad(d2))):
    dltest.skip("skipped: set DL_1X_DIR and provide DOOM1.WAD")
xvfb = None if os.environ.get("DISPLAY") else shutil.which("xvfb-run")
if renderer == "gl" and not os.environ.get("DISPLAY") and not xvfb:
    dltest.skip("skipped: OpenGL capture needs Xvfb or DISPLAY")
# Software tries the SDL dummy driver first.  OpenGL needs Xvfb or a real display.
command = [sys.executable, "-I", os.path.join(dltest.HERE, "compare_frames.py"), "run",
           "--renderer", renderer, "--scene", scene, "--iwad", iwad,
           "--bin1", dltest.exe(d1), "--legacy1", dltest.legacy_wad(d1),
           "--bin2", dltest.exe(d2), "--legacy2", dltest.legacy_wad(d2), "--wads", wads, "--timeout", "180"]
if xvfb:
    command = [xvfb, "-a", "-s", "-screen 0 1280x960x24"] + command
sys.exit(subprocess.call(command))
