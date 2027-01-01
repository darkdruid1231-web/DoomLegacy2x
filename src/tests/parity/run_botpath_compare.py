#!/usr/bin/env python3
"""Compare B_FindNextNode (1x) with BotNodes::FindPath (2x) on one stock map: a seeded set of
start/destination pairs taken from the node graph (plus a repeated query and a start==dest one).

Usage: run_botpath_compare.py <DOOM1.WAD> <1x dir> <2x dir> [episode=1] [map=1] [queries=40]
"""
import os
import random
import sys
import tempfile

import dltest
import ref1x

iwad, d1, d2 = [os.path.abspath(dltest.arg(i)) for i in (1, 2, 3)]
ref1x.need_hook(d1, "DL_BOTPATH")
EP, MAP, NQ = int(dltest.arg(4, "1")), int(dltest.arg(5, "1")), int(dltest.arg(6, "40"))
W = dltest.workdir(keep=tempfile.mkdtemp())


def path(name):
    return os.path.join(W, name)


def two(*extra):
    dltest.run([dltest.exe(d2), "-headless", "-maxtics", "3"] + list(extra)
               + ["-iwad", iwad, "-file", dltest.legacy_wad(d2), "-nosound", "-warp", EP * 10 + MAP],
               cwd=W, limit=120, env=dltest.environment(headless=False))


config = ref1x.empty_config(W)
# the node positions for the queries come from a 2x graph dump (the graph itself is compared by
# run_botnodes_compare.py)
two("-statedump", "s0.txt", "-botnodes", "n0.txt")
nodes = [tuple(map(int, x.split()[1:3])) for x in dltest.lines(path("n0.txt")) if x.startswith("N ")]
if not nodes:
    dltest.fail("no node dump")
r = random.Random(97)
queries = []
for i in range(NQ):
    a, b = r.choice(nodes), r.choice(nodes)
    queries.append("%d,%d,%d,%d" % (a + b))
queries.insert(1, queries[0])  # the same route twice: 1x's stale total_cost must not matter
queries.append("%d,%d,%d,%d" % (nodes[0] + nodes[0]))  # start == destination
Q = ";".join(queries)

dltest.run([dltest.exe(d1), "-iwad", iwad, "-nosound", "-warp", EP, MAP, "+exec", config], cwd=d1, limit=120,
           env=ref1x.env(DL_BOTPATH=path("p1.txt"), DL_BOTPATHQ=Q, DL_STATEDUMP=path("s1.txt"), DL_MAXTICS=3))
two("-statedump", "s2.txt", "-botpath", "p2.txt", "-botpathq", "q" + Q)
print("path dumps in", W)
first, second = dltest.lines(path("p1.txt")), dltest.lines(path("p2.txt"))
if not (first and second):
    dltest.fail("no path dump")
if first != second:
    print("bot paths DIFFER")
    for i in range(max(len(first), len(second))):
        a = first[i] if i < len(first) else ""
        b = second[i] if i < len(second) else ""
        if a != b:
            print("line %d: 1x '%s' 2x '%s'" % (i + 1, a, b))
            break
    sys.exit(1)
asked = [x for x in first if x.startswith("Q")]
print("bot paths agree: %d queries (%d found), %d path nodes"
      % (len(asked), sum(x.endswith(" 1") for x in asked), sum(x.startswith("P") for x in first)))
