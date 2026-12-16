#!/usr/bin/env python3
"""Compare two bot node graph dumps (1x DL_BOTNODES, 2x -botnodes).

Lines: "C count", "N x y", "L x y dir tx ty cost" (map units, order is not significant).
Reports the node count, nodes only in one dump, and link / cost differences.
"""
import sys


def load(path):
    count, nodes, links = None, set(), {}
    for line in open(path):
        p = line.split()
        if not p:
            continue
        if p[0] == 'C':
            count = int(p[1])
        elif p[0] == 'N':
            nodes.add((int(p[1]), int(p[2])))
        elif p[0] == 'L':
            x, y, d, tx, ty, c = map(int, p[1:7])
            links[(x, y, d)] = (tx, ty, c)
    return count, nodes, links


def main():
    if len(sys.argv) < 3:
        sys.exit("usage: compare_botnodes.py <1x dump> <2x dump> [--verbose]")
    verbose = '--verbose' in sys.argv
    c1, n1, l1 = load(sys.argv[1])
    c2, n2, l2 = load(sys.argv[2])
    ok = True
    print("nodes: 1x %d, 2x %d; links: 1x %d, 2x %d" % (len(n1), len(n2), len(l1), len(l2)))
    only1, only2 = sorted(n1 - n2), sorted(n2 - n1)
    if only1 or only2:
        ok = False
        print("nodes only in 1x: %d, only in 2x: %d" % (len(only1), len(only2)))
        if verbose:
            print("  first only-1x:", only1[:5], " first only-2x:", only2[:5])
    diff_target = diff_cost = 0
    missing = extra = 0
    first = None
    for k, v in l1.items():
        w = l2.get(k)
        if w is None:
            missing += 1
            first = first or ("missing in 2x", k, v)
        elif w[:2] != v[:2]:
            diff_target += 1
            first = first or ("target differs", k, v, w)
        elif w[2] != v[2]:
            diff_cost += 1
            first = first or ("cost differs", k, v, w)
    extras = []
    for k in l2:
        if k not in l1:
            extra += 1
            extras.append((k, l2[k]))
    if missing or extra or diff_target or diff_cost:
        ok = False
        print("links: %d only in 1x, %d only in 2x, %d with another target, %d with another cost"
              % (missing, extra, diff_target, diff_cost))
        if first:
            print("  first difference:", first)
        if verbose:
            for e in sorted(extras)[:15]:
                print("  only in 2x:", e)
    if ok:
        print("bot node graphs agree (%d nodes, %d links)" % (len(n1), len(l1)))
    sys.exit(0 if ok else 1)


main()
