#!/usr/bin/env python3
"""Compare a headless 2.x state dump with a chocolate-heretic/hexen reference dump.

usage: compare_raven_dump.py <2x dump> <reference dump>
Reference lines:  P tic x y z health angle prndindex   (see chocolate_raven_dump.patch)
2.x lines:        T tic prndindex / M 1 x y z health    (the player is thing 1)
Exit 0 when the RNG index and the player (x, y, z, health) agree on every tic the 2.x run
covers (it stops at the first non-increasing tic: the dump restarts after the demo ends),
1 on the first divergence, 2 when a dump is empty."""
import os, sys
TOL = float(os.environ.get("POS_TOL", "0.01"))

ref = {}
for l in open(sys.argv[2]):
    a = l.split()
    if a and a[0] == 'P':
        ref[int(a[1])] = (float(a[2]), float(a[3]), float(a[4]), int(a[5]), int(a[7]))
rng, player, last, t = {}, {}, 0, None
for l in open(sys.argv[1]):
    a = l.split()
    if not a:
        continue
    if a[0] == 'T':
        t = int(a[1])
        if t <= last:
            break
        last = t
        rng[t] = int(a[2])
    elif a[0] == 'M' and a[1] == '1' and t is not None:
        player[t] = (float(a[2]), float(a[3]), float(a[4]), int(a[5]))
if not rng or not ref:
    print('empty dump')
    sys.exit(2)
for tic in sorted(rng):
    if tic not in ref:
        break
    r = ref[tic]
    if rng[tic] != r[4]:
        print('RNG diverges at tic %d: 2x %d vanilla %d' % (tic, rng[tic], r[4]))
        sys.exit(1)
    p = player.get(tic)
    if p and (abs(p[0] - r[0]) > TOL or abs(p[1] - r[1]) > TOL or abs(p[2] - r[2]) > TOL or p[3] != r[3]):
        print('player diverges at tic %d: 2x %s vanilla %s' % (tic, p, r[:4]))
        sys.exit(1)
print('in sync for %d tics' % len([t for t in rng if t in ref]))
