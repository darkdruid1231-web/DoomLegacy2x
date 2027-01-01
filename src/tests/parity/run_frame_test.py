#!/usr/bin/env python3
"""One frame, 1.48.18 vs 2.x.  Exit 77 when the iwad or (for gl) OpenGL is missing.

Usage: run_frame_test.py <scene> <DOOM1.WAD> <2x dir> <common/wads dir> [soft|gl]
1x is the recording of it, or a reference build in $DL_1X_DIR (see ref1x.py).
"""
import os
import shutil
import subprocess
import sys

import dltest
import ref1x

scene, iwad, d2, wads = [dltest.arg(i) for i in (1, 2, 3, 4)]
renderer = dltest.arg(5, "soft")
iwad, d1, d2 = ref1x.need(iwad, d2)
xvfb = None if os.environ.get("DISPLAY") or not ref1x.live(d1) else shutil.which("xvfb-run")
if renderer == "gl" and ref1x.live(d1) and not os.environ.get("DISPLAY") and not xvfb:
    dltest.skip("skipped: OpenGL capture of 1.x needs Xvfb or DISPLAY")
command = [sys.executable, os.path.join(dltest.HERE, "compare_frames.py"), "run",
           "--renderer", renderer, "--scene", scene, "--iwad", iwad,
           *(["--bin1", dltest.exe(d1), "--legacy1", dltest.legacy_wad(d1)] if ref1x.live(d1) else []),
           "--bin2", dltest.exe(d2), "--legacy2", dltest.legacy_wad(d2), "--wads", wads, "--timeout", "180"]
if xvfb:
    command = [xvfb, "-a", "-s", "-screen 0 1280x960x24"] + command
sys.exit(subprocess.call(command))
