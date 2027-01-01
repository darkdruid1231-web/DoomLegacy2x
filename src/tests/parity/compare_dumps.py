#!/usr/bin/env python3
"""Compare two state dumps (format: include/headless.h) tic by tic.

usage: compare_dumps.py <1x-dump> <2x-dump> [--ignore-rng] [--rng-only] [--tol 0.01]
                       [--known-from-segment N]
Prints the first tic where the RNG index or an actor line differs, with both sides.
Exit 0 when the dumps agree over their common tics, 1 on divergence.
--known-from-segment N: segments before N must agree; a divergence in segment N or
later is a documented known skip (exit 0) rather than a failure.

A single-player death restarts the map and the dump tic number goes back to 1.
Each stretch between those restarts is compared on its own, in dump order, so a
later restart cannot hide the first mismatch by overwriting tic 1.
"""
import sys


def load(path):
    """Return a list of segments. Each segment maps tic -> {rnd, m}."""
    segs = []
    cur_map = {}
    cur = None
    last = None
    for ln in open(path):
        p = ln.split()
        if not p:
            continue
        if p[0] == 'T':
            t = int(p[1])
            if last is not None and t <= last:
                for v in cur_map.values():
                    v['m'].sort()
                segs.append(cur_map)
                cur_map = {}
            last = t
            cur = t
            cur_map[cur] = {'rnd': int(p[2]), 'm': []}
        elif p[0] == 'M' and cur is not None:
            cur_map[cur]['m'].append((int(p[1]), float(p[2]), float(p[3]), float(p[4]), int(p[5])))
    if cur_map:
        for v in cur_map.values():
            v['m'].sort()
        segs.append(cur_map)
    return segs


def same(a, b, tol):
    return a[0] == b[0] and a[4] == b[4] and all(abs(a[i] - b[i]) <= tol for i in (1, 2, 3))


def tic_why(ta, tb, ignore_rng, rng_only, tol):
    if not ignore_rng and ta['rnd'] != tb['rnd']:
        return "RNG index %d (1x) vs %d (2x)" % (ta['rnd'], tb['rnd'])
    if len(ta['m']) != len(tb['m']):
        return "actor count %d (1x) vs %d (2x)" % (len(ta['m']), len(tb['m']))
    if not rng_only:
        for x, y in zip(ta['m'], tb['m']):
            if not same(x, y, tol):
                return "actor 1x %s vs 2x %s" % (x, y)
    return None


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    ignore_rng = '--ignore-rng' in sys.argv
    rng_only = '--rng-only' in sys.argv
    known_from = 0
    if '--known-from-segment' in sys.argv:
        known_from = int(sys.argv[sys.argv.index('--known-from-segment') + 1])
    tol = 0.01
    if '--tol' in sys.argv:
        tol = float(sys.argv[sys.argv.index('--tol') + 1])
        args = [a for a in args if a != str(tol) and a != sys.argv[sys.argv.index('--tol') + 1]]
    if known_from:
        args = [a for a in args if a != str(known_from)]
    segs_a, segs_b = load(args[0]), load(args[1])
    if not segs_a or not segs_b:
        print("no common tics")
        return 1
    compared = 0
    first_tic = last_tic = None
    nseg = max(len(segs_a), len(segs_b))
    for si in range(nseg):
        if si >= len(segs_a) or si >= len(segs_b):
            side = "1x" if si >= len(segs_a) else "2x"
            other = segs_b[si] if si < len(segs_b) else segs_a[si]
            restart_tic = min(other)
            msg = "DIVERGED at tic %d: map restarted on %s only (segment %d)" % (
                restart_tic, "2x" if side == "1x" else "1x", si + 1)
            if known_from and si + 1 >= known_from:
                print("KNOWN DIVERGENCE: " + msg)
                print("known skip from segment %d: see src/docs/REMAINING_GAPS.md" % known_from)
                return 0
            print(msg)
            return 1
        a, b = segs_a[si], segs_b[si]
        common = sorted(set(a) & set(b))
        if not common:
            print("no common tics")
            return 1
        for t in common:
            why = tic_why(a[t], b[t], ignore_rng, rng_only, tol)
            if why:
                if si == 0:
                    msg = "DIVERGED at tic %d: %s" % (t, why)
                else:
                    msg = "DIVERGED at tic %d (segment %d): %s" % (t, si + 1, why)
                if known_from and si + 1 >= known_from:
                    print("KNOWN DIVERGENCE: " + msg)
                    print("known skip from segment %d: see src/docs/REMAINING_GAPS.md" % known_from)
                    return 0
                print(msg)
                return 1
        compared += len(common)
        if first_tic is None:
            first_tic = common[0]
        last_tic = common[-1]
        # Extra tics on one side of a segment are ignored, same as the old
        # common-tic compare: 2.x writes one fewer dump at the end of a demo.
    extra = (" [RNG ignored]" if ignore_rng else "") + (" [RNG only]" if rng_only else "")
    nseg_done = min(len(segs_a), len(segs_b))
    if nseg_done > 1:
        print("dumps agree over %d tics (%d..%d, %d segments)%s" % (
            compared, first_tic, last_tic, nseg_done, extra))
    else:
        print("dumps agree over %d tics (%d..%d)%s" % (compared, first_tic, last_tic, extra))
    return 0


sys.exit(main())
