#!/usr/bin/env python3
"""Regression test for issue #35 (Phobia wad backwards compatibility).

Runs the engine headless on DOOM2.WAD + phobiata.wad with -statedump and checks the behaviours that
broke when DEHACKED lumps were read from the wrong file:
  - the intro script's teleport succeeds (was "teleport-blocked" by monsters)
  - the "Welcome to Phobia..." tip fires
  - no FraggleScript errors are raised

Usage: phobia_regression.py <doomlegacy binary>
Environment:
  DOOMLEGACY_IWAD     path to DOOM2.WAD            (test is skipped if unset/missing)
  DOOMLEGACY_PHOBIA   path to phobiata.wad         (test is skipped if unset/missing)
Needs legacy.wad next to the binary.  Uses xvfb-run when there is no display.
Exit 77 means "skipped" (see SKIP_RETURN_CODE in tests/CMakeLists.txt).
"""
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "parity"))
import dltest  # noqa: E402

binary = os.path.abspath(dltest.arg(1))
iwad = os.environ.get("DOOMLEGACY_IWAD", "")
pwad = os.environ.get("DOOMLEGACY_PHOBIA", "")
if not os.path.isfile(binary):
    dltest.skip("SKIP: engine binary not found: " + binary)
if not os.path.isfile(iwad):
    dltest.skip("SKIP: set DOOMLEGACY_IWAD to DOOM2.WAD")
if not os.path.isfile(pwad):
    dltest.skip("SKIP: set DOOMLEGACY_PHOBIA to phobiata.wad")
if not os.path.isfile(os.path.join(os.path.dirname(binary), "legacy.wad")):
    dltest.skip("SKIP: legacy.wad missing next to the binary")
wrapper = []
if os.name != "nt" and not os.environ.get("DISPLAY"):
    if not shutil.which("xvfb-run"):
        dltest.skip("SKIP: no DISPLAY and no xvfb-run")
    wrapper = ["xvfb-run", "-a", "-s", "-screen 0 1024x768x24"]
W = dltest.workdir()
log = os.path.join(W, "dump.log")
code = dltest.run(wrapper + [binary, "-iwad", os.path.abspath(iwad), "-file", os.path.abspath(pwad), "-warp", "1",
                             "-skill", "3", "-nosound", "-statedump", log, "-dumpevery", "0", "-dumpmaxtic", "300"],
                  cwd=os.path.dirname(binary), limit=240,
                  env=dltest.environment(headless=False, SDL_AUDIODRIVER="dummy", LIBGL_ALWAYS_SOFTWARE=1))
if code != 0:
    dltest.fail("engine exited with %d" % code)

failed = False
for what, pattern, wanted in (("teleport happens", r"^E [0-9]+ teleport x=", True),
                              ("teleport is not blocked", r"^E [0-9]+ teleport-blocked", False),
                              ("welcome tip is shown", r"timedtip.*Welcome to Phobia", True),
                              ("no FraggleScript errors", r"^E [0-9]+ scripterr", False)):
    found = sum(bool(re.search(pattern, line)) for line in dltest.lines(log))
    if (found > 0) != wanted:
        print("FAIL: %s (pattern '%s', %d matches, wanted %s)"
              % (what, pattern, found, "present" if wanted else "absent"))
        failed = True
    else:
        print("ok:   " + what)
sys.exit(1 if failed else 0)
