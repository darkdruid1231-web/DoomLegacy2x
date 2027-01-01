#!/usr/bin/env python3
"""Replay a Heretic or Hexen demo in headless 2.x and require the same RNG index and player state on
every tic as the reference dump from chocolate-doom (chocolate_raven_dump.patch, HX_DUMP=<file>).

usage: run_raven_demo_test.py <heretic|hexen> <2x dir> <demo number> [tics=3300]
The Heretic demos compare with the recordings made with the shareware Heretic, which get_test_data.sh puts
beside the build (DL_HERETIC_WAD and DL_CHOCOLATE_HERETIC: see run_raven_synth_test.py).
Without a dump in DL_RAVEN_REF the Hexen demos skip with 77:
  DL_HERETIC_WAD / DL_HEXEN_WAD   the commercial IWAD
  DL_RAVEN_REF                    a directory with <game>_demo<N>.txt, the HX_DUMP output of a
                                  chocolate-doom built with chocolate_raven_dump.patch
"""
import os

import dltest
import raven

GAME, d2, K = dltest.arg(1), dltest.arg(2), dltest.arg(3)
N = dltest.arg(4, "3300")
if GAME not in ("heretic", "hexen"):
    dltest.skip()
ref = os.path.abspath(os.path.join(os.environ.get("DL_RAVEN_REF", ""), "%s_demo%s.txt" % (GAME, K)))
W = dltest.workdir()
if os.path.isfile(ref):
    iwad, d2 = dltest.need_game(os.environ.get("DL_%s_WAD" % GAME.upper(), ""), d2)
elif GAME == "heretic":
    iwad, chocolate, d2 = raven.heretic_inputs(d2)
    raven.reference(W, chocolate, iwad, ["-timedemo", "demo" + K], "heretic-demo" + K)
    ref = os.path.join(W, "ref.txt")
else:
    dltest.skip("skipped: no reference dump in DL_RAVEN_REF")
dltest.run([dltest.exe(d2), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-maxtics", N,
            "-statedump", "s2.txt", "-playdemo", "demo" + K],
           cwd=W, limit=240, env=dltest.environment(W, headless=False))
raven.compare(W, ref)
