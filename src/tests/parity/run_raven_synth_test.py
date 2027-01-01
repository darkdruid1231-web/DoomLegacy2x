#!/usr/bin/env python3
"""Play a seeded random-input Heretic demo on one map in headless 2.x and in chocolate-heretic and
require the same RNG index and player state on every tic.  Covers maps and play the three shipped
demos never reach.

usage: run_raven_synth_test.py <2x dir> <episode> <map> <seed> [tics=1500] [skill=3] [players=1] [deathmatch=0]
The maps of episode 1 compare with the recordings made with the shareware Heretic (get_test_data.sh puts it
beside the build).  The others skip with 77 without these, which are not in the repository:
  DL_HERETIC_WAD         the commercial IWAD
  DL_CHOCOLATE_HERETIC   a chocolate-heretic built with chocolate_raven_dump.patch and, for more than one
                         player, chocolate_raven_actors.patch; DL_1X_RECORD=1 saves a new recording
KEEP_DIR=<dir> keeps demo.wad, ref.txt and s2.txt there (for raven_callers.py and for reading them).
"""
import os

import dltest
import raven

d2, EP, MP, SEED = dltest.arg(1), dltest.arg(2), dltest.arg(3), dltest.arg(4)
N, SK = int(dltest.arg(5, "1500")), dltest.arg(6, "3")
NP, DM = dltest.arg(7, "1"), dltest.arg(8, "0")
deathmatch = ["-deathmatch"] if DM == "1" else []
iwad, chocolate, d2 = raven.heretic_inputs(d2)
if EP != "1" and raven.is_shareware(iwad):
    dltest.skip("skipped: the shareware Heretic has only episode 1")
W = dltest.workdir(keep=os.environ.get("KEEP_DIR"))
raven.generate("gen_raven_demo.py", os.path.join(W, "demo.wad"), EP, MP, SEED, N, SK, NP)
# vanilla ends a demo at the first respawn unless -demoextend is given; give it so that respawns
# are compared too
raven.play(W, chocolate, iwad, d2, N, deathmatch + ["-demoextend"], deathmatch,
           "%s -demoextend" % " ".join(deathmatch),
           "heretic-e%sm%ss%s-%d-skill%s-%sp%s" % (EP, MP, SEED, N, SK, NP, "-dm" if deathmatch else ""))
raven.compare(W, os.path.join(W, "ref.txt"))
