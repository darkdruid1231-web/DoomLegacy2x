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
# RUN0_ONLY=1 compares only the first run of tics: the level a dead player is sent back to under -demoextend is out of
# demo scope (vanilla ends the demo there, and its respawn keeps the RNG index while 2.x starts a new game).
RUN0_ONLY = os.environ.get("RUN0_ONLY") == "1"

# A dump restarts its tic count whenever the level is loaded again (a single-player respawn under -demoextend,
# or the demo ending in 2.x). The k-th run of tics of one dump is compared with the k-th run of the other.
ref, refm, rseg, rlast = {}, {}, 0, 0
for l in open(sys.argv[2]):
    a = l.split()
    if a and a[0] == 'P':
        if int(a[1]) <= rlast:
            rseg += 1
        rlast = int(a[1])
        k = (rseg, rlast)
        ref[k] = (float(a[2]), float(a[3]), float(a[4]), int(a[5]), int(a[7]))
    elif a and a[0] == 'M':
        refm.setdefault((rseg, int(a[1])), []).append((float(a[2]), float(a[3]), float(a[4]), int(a[5])))
rng, player, last, t, seg = {}, {}, 0, None, 0
for l in open(sys.argv[1]):
    a = l.split()
    if not a:
        continue
    if a[0] == 'T':
        if int(a[1]) <= last:
            seg += 1
        last = t = int(a[1])
        t = (seg, t)
        rng[t] = int(a[2])
    elif a[0] == 'M' and a[1] == '1' and t is not None:
        # several local players (a cooperative demo): the reference dump P line is player 1, so any of them may match
        player.setdefault(t, []).append((float(a[2]), float(a[3]), float(a[4]), int(a[5])))
if not rng or not ref:
    print('empty dump')
    sys.exit(2)
rmax = {}
for (sg, tc) in ref:
    rmax[sg] = max(rmax.get(sg, 0), tc)
for tic in sorted(rng):
    if tic not in ref or (RUN0_ONLY and tic[0]):
        continue
    r = ref[tic]
    if rng[tic] != r[4]:
        print('RNG diverges at tic %d: 2x %d vanilla %d' % (tic[1], rng[tic], r[4]) + (' (run %d)' % tic[0] if tic[0] else ''))
        sys.exit(1)
    ps = player.get(tic)
    # Only the last tic of a run, and only when BOTH dumps then start another run: vanilla
    # ends the demo on that level-exit tic while 2.x has already loaded the next map, so
    # player positions on that one tic are not comparable. RNG on that tic is still compared.
    # A later segment on only one side is a real divergence and is not excluded.
    ref_continues = any(k[0] > tic[0] for k in ref)
    x2_continues = any(k[0] > tic[0] for k in rng)
    level_exit = tic[1] == rmax[tic[0]] and ref_continues and x2_continues
    if ps and not level_exit and not any(abs(p[0] - r[0]) <= TOL and abs(p[1] - r[1]) <= TOL and abs(p[2] - r[2]) <= TOL and p[3] == r[3]
                      for p in ps):
        print('player diverges at tic %d: 2x %s vanilla %s' % (tic[1], ps, r[:4]))
        sys.exit(1)
    # the other players of a cooperative demo are only M lines in the reference dump
    for p in (ps or []):
        if level_exit or (tic[1] == rmax[tic[0]] and tic[0] == max(rmax)):
            break  # the reference demo ends here (a level exit): 2.x already started the next map
        if p[3] <= 0:
            continue  # a dead player: the reference dump leaves the corpse out
        if not any(abs(p[0] - m[0]) <= TOL and abs(p[1] - m[1]) <= TOL and abs(p[2] - m[2]) <= TOL and p[3] == m[3]
                   for m in refm.get((tic[0], tic[1]), []) + [r[:4]]):
            print('player diverges at tic %d: 2x %s is not in the reference dump' % (tic[1], p))
            sys.exit(1)
print('in sync for %d tics' % len([t for t in rng if t in ref]))
