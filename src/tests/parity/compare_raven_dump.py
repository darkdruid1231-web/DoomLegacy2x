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

ref, refm = {}, {}
for l in open(sys.argv[2]):
    a = l.split()
    if a and a[0] == 'P':
        ref[int(a[1])] = (float(a[2]), float(a[3]), float(a[4]), int(a[5]), int(a[7]))
    elif a and a[0] == 'M':
        refm.setdefault(int(a[1]), []).append((float(a[2]), float(a[3]), float(a[4]), int(a[5])))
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
        # several local players (a cooperative demo): the reference dump P line is player 1, so any of them may match
        player.setdefault(t, []).append((float(a[2]), float(a[3]), float(a[4]), int(a[5])))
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
    ps = player.get(tic)
    if ps and not any(abs(p[0] - r[0]) <= TOL and abs(p[1] - r[1]) <= TOL and abs(p[2] - r[2]) <= TOL and p[3] == r[3]
                      for p in ps):
        print('player diverges at tic %d: 2x %s vanilla %s' % (tic, ps, r[:4]))
        sys.exit(1)
    # the other players of a cooperative demo are only M lines in the reference dump
    for p in (ps or []):
        if tic == max(ref):
            break  # the reference demo ends here (a level exit): 2.x already started the next map
        if p[3] <= 0:
            continue  # a dead player: the reference dump leaves the corpse out
        if not any(abs(p[0] - m[0]) <= TOL and abs(p[1] - m[1]) <= TOL and abs(p[2] - m[2]) <= TOL and p[3] == m[3]
                   for m in refm.get(tic, []) + [r[:4]]):
            print('player diverges at tic %d: 2x %s is not in the reference dump' % (tic, p))
            sys.exit(1)
print('in sync for %d tics' % len([t for t in rng if t in ref]))
