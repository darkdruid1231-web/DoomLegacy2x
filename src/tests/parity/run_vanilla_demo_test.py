#!/usr/bin/env python3
"""Replay a title demo of Doom 1.9 or Freedoom in headless 2.x and require the RNG index and the players of
chocolate-doom on every tic.  Without that a demo drifts off, and its player walks into a wall or dies early.

usage: run_vanilla_demo_test.py <freedoom|doom1> <2x dir> <demo number>
Both IWADs come from get_test_data.sh: Freedoom is DOOM1.WAD beside the build, Doom is shareware/DOOM1.WAD.
It compares with a recording (recorded/vanilla-*).  With DL_CHOCOLATE_DOOM (chocolate-doom built with
chocolate_doom_dump.patch) that runs again instead, and DL_1X_RECORD=1 saves what it wrote.
"""
import os

import dltest
import ref1x

GAME, d2, K = dltest.arg(1), dltest.arg(2), dltest.arg(3)
LONGEST = 8000  # tics, more than any of these demos has


def load(path):
    """[(tic, RNG index, [living player, ...]), ...]"""
    tics = []
    with open(path) as f:
        for line in f:
            p = line.split()
            if p[0] == "T":
                tics.append((int(p[1]), int(p[2]), []))
            elif p[1] == "1" and int(p[5]) > 0:
                tics[-1][2].append([float(v) for v in p[2:]])
    for tic in tics:
        tic[2].sort()
    return tics


def same(ours, theirs):
    return (ours[:2] == theirs[:2] and len(ours[2]) == len(theirs[2])
            and all(abs(a - b) < 0.01 for p, q in zip(ours[2], theirs[2]) for a, b in zip(p, q)))


iwad, d2 = dltest.need_game(os.path.join(d2, "shareware" if GAME == "doom1" else "", "DOOM1.WAD"), d2)
W = dltest.workdir()
ref, dump, name = os.path.join(W, "ref.txt"), os.path.join(W, "s2.txt"), "vanilla-%s-demo%s" % (GAME, K)
chocolate = os.environ.get("DL_CHOCOLATE_DOOM", "")
about = {"iwad": ref1x.sha1(iwad), "recipe": ref1x.recipe(["-timedemo", "demo" + K], W, {})}
if chocolate:
    dltest.run([os.path.abspath(chocolate), "-iwad", iwad, "-nosound", "-nogui", "-timedemo", "demo" + K],
               cwd=W, limit=240, env=dltest.environment(W, HX_DUMP=ref))
    if os.environ.get("DL_1X_RECORD"):
        with open(ref) as f:
            kept = [line for line in f if line.startswith(("T ", "M 1 "))]  # the RNG index tells of the monsters
        dltest.write(ref, "".join(kept).encode("ascii"))
        ref1x.save(name, about, [ref])
else:
    ref1x.restore(name, about, [ref])
dltest.run([dltest.exe(d2), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-maxtics", LONGEST,
            "-statedump", dump, "-playdemo", "demo" + K], cwd=W, limit=240, env=dltest.environment(W, headless=False))

ours, vanilla = load(dump), load(ref)
for a, b in zip(ours, vanilla):
    if not same(a, b):
        dltest.fail("first difference (tic, RNG index, players): 2.x %s, vanilla %s" % (a, b))
# vanilla writes one idle tic more at the end
if len(ours) < len(vanilla) - 1:
    dltest.fail("2.x stops after %d of %d tics" % (len(ours), len(vanilla)))
print("%d tics as in vanilla" % len(ours))
