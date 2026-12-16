#!/usr/bin/env python3
"""Compare two state dumps (format: include/headless.h) tic by tic.

usage: compare_dumps.py <1x-dump> <2x-dump> [--ignore-rng] [--rng-only] [--tol 0.01]
Prints the first tic where the RNG index or an actor line differs, with both sides.
Exit 0 when the dumps agree over their common tics, 1 on divergence.
"""
import sys


def load(path):
    tics = {}
    cur = None
    for ln in open(path):
        p = ln.split()
        if not p:
            continue
        if p[0] == 'T':
            cur = int(p[1])
            tics[cur] = {'rnd': int(p[2]), 'm': []}
        elif p[0] == 'M' and cur is not None:
            tics[cur]['m'].append((int(p[1]), float(p[2]), float(p[3]), float(p[4]), int(p[5])))
    for t in tics.values():
        t['m'].sort()
    return tics


def same(a, b, tol):
    return a[0] == b[0] and a[4] == b[4] and all(abs(a[i] - b[i]) <= tol for i in (1, 2, 3))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    ignore_rng = '--ignore-rng' in sys.argv
    rng_only = '--rng-only' in sys.argv
    tol = 0.01
    if '--tol' in sys.argv:
        tol = float(sys.argv[sys.argv.index('--tol') + 1])
        args = [a for a in args if a != str(tol) and a != sys.argv[sys.argv.index('--tol') + 1]]
    a, b = load(args[0]), load(args[1])
    common = sorted(set(a) & set(b))
    if not common:
        print("no common tics")
        return 1
    for t in common:
        ta, tb = a[t], b[t]
        why = None
        if not ignore_rng and ta['rnd'] != tb['rnd']:
            why = "RNG index %d (1x) vs %d (2x)" % (ta['rnd'], tb['rnd'])
        elif len(ta['m']) != len(tb['m']):  # actor count
            why = "actor count %d (1x) vs %d (2x)" % (len(ta['m']), len(tb['m']))
        elif not rng_only:
            for x, y in zip(ta['m'], tb['m']):
                if not same(x, y, tol):
                    why = "actor 1x %s vs 2x %s" % (x, y)
                    break
        if why:
            print("DIVERGED at tic %d: %s" % (t, why))
            return 1
    print("dumps agree over %d tics (%d..%d)%s" % (len(common), common[0], common[-1],
                                                    (" [RNG ignored]" if ignore_rng else "") + (" [RNG only]" if rng_only else "")))
    return 0


sys.exit(main())
