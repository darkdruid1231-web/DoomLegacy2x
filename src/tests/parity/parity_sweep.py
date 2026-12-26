#!/usr/bin/env python3
"""Run many random-input parity cases in parallel and print one table: which ones are in sync, and
for the ones that are not, the first tic that differs and the first actor that differs.

usage: parity_sweep.py <heretic|hexen> <2x build dir> <spec>...
  heretic spec  EPISODE:MAP:SEED      e.g. 3:2:34
  hexen spec    MAP:SEED              e.g. 7:8
  A MAP or SEED may be a range:  1:1-9:5   (episode 1, maps 1 to 9, seed 5);  1-13:4   (Hexen maps 1 to 13, seed 4)
Environment (all optional):
  TICS=1500 SKILL=3 PLAYERS=1 DM=0 (Heretic deathmatch) CLASS=0 (Hexen: 0 fighter, 1 cleric, 2 mage)
  JOBS=<n>        parallel cases (default: the CPU count)
  OUT=<dir>       results (default ./sweep_out): results.tsv, and one directory per failing case with demo.wad and
                  the two dumps (passing cases are deleted unless KEEP_ALL=1)
  REF_CACHE=<dir> vanilla dumps are cached here (default $OUT/refcache), so a second sweep after a 2.x change only
                  reruns 2.x
Inputs as for run_raven_synth_test.py / run_hexen_synth_test.py (DL_HERETIC_WAD, DL_CHOCOLATE_HERETIC, ...).
Quick check after every change: TICS=300 with a few dozen cases.  Before a commit: the ctest, then a wider sweep.
Exit 0 if every case is in sync, 1 if one is not, 77 if the inputs are missing.
"""
import os
import shutil
import sys
from concurrent.futures import ThreadPoolExecutor

import dltest


def usage():
    print(__doc__)
    sys.exit(2)


if len(sys.argv) < 4 or sys.argv[1] not in ("heretic", "hexen"):
    usage()
GAME, d2, specs = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3:]
setting = {name: os.environ.get(name) or default for name, default in
           (("TICS", "1500"), ("SKILL", "3"), ("PLAYERS", "1"), ("DM", "0"), ("CLASS", "0"))}
JOBS = int(os.environ.get("JOBS") or os.cpu_count() or 2)
OUT = os.path.abspath(os.environ.get("OUT") or "sweep_out")
os.makedirs(OUT, exist_ok=True)
environment = dict(os.environ, REF_CACHE=os.environ.get("REF_CACHE") or os.path.join(OUT, "refcache"))


def expand(part):
    """3-5 -> 3 4 5, 7 -> 7"""
    low, _, high = part.partition("-")
    return [str(n) for n in range(int(low), int(high) + 1)] if high else [low]


cases = []
for spec in specs:
    part = spec.split(":")
    if len(part) != (3 if GAME == "heretic" else 2):
        usage()
    if GAME == "heretic":
        cases += [(part[0], m, s) for m in expand(part[1]) for s in expand(part[2])]
    else:
        cases += [(m, s) for m in expand(part[0]) for s in expand(part[1])]


def synth(case, tics, keep=None):
    """(exit code, last line) of one case."""
    if GAME == "heretic":
        command = dltest.script("run_raven_synth_test.py", d2, *case, tics, setting["SKILL"], setting["PLAYERS"],
                                setting["DM"])
    else:
        command = dltest.script("run_hexen_synth_test.py", d2, *case, tics, setting["SKILL"], setting["CLASS"],
                                setting["PLAYERS"])
    env = dict(environment, KEEP_DIR=keep or "")
    code, said = dltest.output(command, env=env)
    return code, (said.splitlines() or [""])[-1]


def one(case):
    name = "%s_%s" % (GAME, "_".join(case))
    directory = os.path.join(OUT, name)
    shutil.rmtree(directory, ignore_errors=True)
    _, said = synth(case, setting["TICS"], directory)
    ok = said.startswith("in sync")
    if ok:
        tics = said[len("in sync for "):].split(" tics")[0]
        # vanilla ends a demo early when the player dies and -demoextend cannot continue (a reload); say so
        if tics.isdigit() and int(tics) < int(setting["TICS"]) * 9 // 10:
            said += " (SHORT: the run ended before %s)" % setting["TICS"]
    elif not said.startswith("FAIL"):
        _, actor = dltest.output([sys.executable, "-I", os.path.join(dltest.HERE, "actor_diff.py"),
                                  os.path.join(directory, "s2.txt"), os.path.join(directory, "ref.txt"), "--max", "1"])
        said += " | " + " ".join(actor.splitlines()[:2])
    if ok and not os.environ.get("KEEP_ALL"):
        shutil.rmtree(directory, ignore_errors=True)
    result = (name, "ok" if ok else "DIFF", said)
    print("%-20s %-4s %s" % result, flush=True)
    return result


# a skipped case (missing inputs) must not look like a pass
if synth(("1", "1", "1") if GAME == "heretic" else ("1", "1"), 5)[0] == dltest.SKIP:
    print("inputs missing (see the top of this script)")
    sys.exit(dltest.SKIP)
with ThreadPoolExecutor(JOBS) as pool:
    results = sorted(pool.map(one, cases))
table = os.path.join(OUT, "results.tsv")
dltest.write(table, "".join("\t".join(r) + "\n" for r in results))
bad = sum(r[1] == "DIFF" for r in results)
print("%d of %d in sync (%s; failing cases kept in %s/<id>/)" % (len(results) - bad, len(results), table, OUT))
sys.exit(1 if bad else 0)
