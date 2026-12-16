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
            rows.setdefault(int(p[1]) + (shift if path == sys.argv[2] else 0), []).append(tuple(int(x) for x in p[3:]))
    return rows

# --shift N: add N to the tic numbers of the 2x dump (a bot may start a tic later in one engine)
shift = 0
if '--shift' in sys.argv:
    i = sys.argv.index('--shift')
    shift = int(sys.argv[i + 1])
    del sys.argv[i:i + 2]

if sys.argv[1] == '--look':
    # "K tic best_item other_item enemy other_enemy teammate other_teammate missile": x,y,weight or -
    def loadk(path):
        return {int(l.split()[1]) + (shift if path == sys.argv[3] else 0): l.split()[2:] for l in open(path) if l.startswith('K ')}
    ka, kb = loadk(sys.argv[2]), loadk(sys.argv[3])
    common = sorted(set(ka) & set(kb))
    if not common:
        print("look: no common looks")
        sys.exit(1)
    bad = [t for t in common if ka[t] != kb[t]]
    for t in bad[:8]:
        print("look tic %d: 1x %s  2x %s" % (t, ka[t], kb[t]))
    if bad:
        print("look: %d of %d looks differ" % (len(bad), len(common)))
        sys.exit(1)
    print("bot looks agree over %d looks" % len(common))
    sys.exit(0)

a, b = load(sys.argv[1]), load(sys.argv[2])
# 2x forward/side are twice the 1x ones (100 = full run, 1x 50); 1x chars wrap, so compare 2x/2
# 1x buttons are vanilla bits (attack 1, use 2, change 4, weapon<<3, jump 64); 2x uses (2x weapon + 1) << 4
VANILLA_TO_2X_WEAPON = [0, 2, 3, 5, 6, 7, 8, 1, 4]
def buttons2x(v):
    b = (v & 3) | (4 if v & 64 else 0)  # 1x BT_JUMP is 64, 2x BT_JUMP is 4
    if v & 4:
        b |= (VANILLA_TO_2X_WEAPON[(v & 0x38) >> 3] + 1) << 4
    return b
def scale(r):
    return {t: [(max(-128, min(127, v[0] * 2)), max(-128, min(127, v[1] * 2))) + v[2:4] + (buttons2x(v[4]),) + v[5:] for v in vs] for t, vs in r.items()}
a = scale(a)
# The last field is the pawn angle when the dump is written. A bot that presses "use" to respawn has its new
# pawn at that point in 2x (the respawn is done in the same tic) but not in 1x, so it is not compared then.
def same(x, y):
    return x == y or (len(x) == len(y) and all(p[:-1] == q[:-1] and p[4] & 2 for p, q in zip(x, y)))
common = sorted(set(a) & set(b))
bad = 0
for t in common:
    if not same(a[t], b[t]):
        bad += 1
        if bad <= 8:
            print("tic %d: 1x %s  2x %s" % (t, a[t], b[t]))
if not common:
    print("no common tics")
    sys.exit(1)
if bad:
    print("%d of %d tics differ (first at tic %d)" % (bad, len(common), next(t for t in common if not same(a[t], b[t]))))
    sys.exit(1)
print("bot ticcmds agree over %d tics" % len(common))
