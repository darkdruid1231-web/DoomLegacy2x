#!/usr/bin/env python3
"""Compare two bot ticcmd dumps ("C tic player forward side yaw pitch buttons ticflags angle").

usage: compare_cmds.py <1x dump> <2x dump> [--tics N]
The player numbers differ between the engines (1x counts from 0, 2x from 1): bots are matched by order.
Exit 0 when all common tics agree, else print the first differing tics and exit 1.
"""
import sys

def load(path):
    rows = {}
    for l in open(path):
        p = l.split()
        if p and p[0] == 'C':
            rows.setdefault(int(p[1]), []).append(tuple(int(x) for x in p[3:]))
    return rows

a, b = load(sys.argv[1]), load(sys.argv[2])
common = sorted(set(a) & set(b))
bad = 0
for t in common:
    if a[t] != b[t]:
        bad += 1
        if bad <= 8:
            print("tic %d: 1x %s  2x %s" % (t, a[t], b[t]))
if not common:
    print("no common tics")
    sys.exit(1)
if bad:
    print("%d of %d tics differ (first at tic %d)" % (bad, len(common), next(t for t in common if a[t] != b[t])))
    sys.exit(1)
print("bot ticcmds agree over %d tics" % len(common))
