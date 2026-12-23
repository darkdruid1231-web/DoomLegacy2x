#!/usr/bin/env python3
"""First tic at which an actor differs between the 2.x dump and the vanilla (chocolate) dump.

compare_raven_dump.py stops at the first RNG or player difference. The actor that went wrong is usually wrong
several tics earlier, so this compares every shootable thing (monsters, other players) tic by tic and names the
first one that differs.

usage: actor_diff.py <2x dump> <vanilla dump> [--lo TIC] [--hi TIC] [--all-runs] [--max N]
       actor_diff.py selftest

Both dumps list the same things per tic: the 2.x dump needs DL_DUMP_SHOOTABLE=1 (the synth test scripts set it),
the vanilla dump needs chocolate built with chocolate_raven_dump.patch and chocolate_raven_actors.patch.
  2.x:      T tic rngindex / M doomednum x y z health
  vanilla:  P tic x y z health angle rngindex / M tic x y z health
A thing matches when x, y, z and health agree to 0.02. What is left over on either side is a difference; each
leftover is paired with the nearest leftover on the other side so you can see which field moved. The player of
the vanilla P line is not in the vanilla M list, and a dead player is not shootable, so both are taken out of the
2.x list first.
Exit 0 = in sync, 1 = a difference, 2 = a dump is empty.
"""
import math
import os
import sys

EPS = 0.02


def load(path_x, path_v, all_runs):
    """Return {(run, tic): ([2x things], [vanilla things], vanilla player or None)}."""
    xs, vs, pl = {}, {}, {}
    run, last = 0, 0
    for line in open(path_v):
        a = line.split()
        if not a:
            continue
        if a[0] == 'P':
            if int(a[1]) <= last:
                run += 1
            last = int(a[1])
            pl[(run, last)] = (float(a[2]), float(a[3]), float(a[4]))
            vs.setdefault((run, last), [])
        elif a[0] == 'M':
            vs.setdefault((run, int(a[1])), []).append((float(a[2]), float(a[3]), float(a[4]), int(a[5])))
    run, last, cur = 0, 0, None
    for line in open(path_x):
        a = line.split()
        if not a:
            continue
        if a[0] == 'T':
            if int(a[1]) <= last:
                run += 1
            last = int(a[1])
            cur = (run, last)
            xs.setdefault(cur, [])
        elif a[0] == 'M' and cur is not None:
            xs.setdefault(cur, []).append((int(a[1]), float(a[2]), float(a[3]), float(a[4]), int(a[5])))
    out = {}
    for k in sorted(set(xs) & set(vs)):  # a tic only one dump reached is not compared
        if not all_runs and k[0]:
            continue
        out[k] = (xs.get(k, []), vs.get(k, []), pl.get(k))
    return out


def same(x, v):
    return abs(x[0] - v[0]) <= EPS and abs(x[1] - v[1]) <= EPS and abs(x[2] - v[2]) <= EPS and x[3] == v[3]


def diff_tic(xl, vl, player):
    """Leftovers of one tic: (2x only, vanilla only)."""
    xl = list(xl)
    if player is not None:  # the vanilla M list has no player 1; drop it from the 2.x list
        for i, t in enumerate(xl):
            if t[0] == 1 and all(abs(t[1 + j] - player[j]) <= EPS for j in range(3)):
                del xl[i]
                break
    # a dead player is not MF_SHOOTABLE, so vanilla leaves it out of the M list
    xl = [t for t in xl if not (t[0] == 1 and t[4] <= 0)]
    xs = [t[1:] for t in xl]
    vs = list(vl)
    for x in list(xs):
        for v in vs:
            if same(x, v):
                xs.remove(x)
                vs.remove(v)
                break
    return xs, vs, xl


def report(key, xs, vs, xl, vl, mx):
    run, tic = key
    print('first actor difference at tic %d%s: %d only in 2.x, %d only in vanilla (of %d and %d things)' %
          (tic, '' if not run else ' (run %d)' % run, len(xs), len(vs), len(xl), len(vl)))
    names = {}
    for t in xl:
        names.setdefault(t[1:], t[0])
    pairs, rest_x = [], list(xs)
    for v in vs:
        best = min(rest_x, key=lambda x: math.hypot(x[0] - v[0], x[1] - v[1]), default=None)
        if best is not None and math.hypot(best[0] - v[0], best[1] - v[1]) < 200:
            pairs.append((v, best))
            rest_x.remove(best)
        else:
            pairs.append((v, None))
    shown = 0
    for v, x in pairs:
        if shown >= mx:
            print('  ... (%d more)' % (len(pairs) + len(rest_x) - shown))
            return
        shown += 1
        if x is None:
            print('  vanilla only: x=%.2f y=%.2f z=%.2f hp=%d' % v)
        else:
            what = [n + ' %.2f -> %.2f' % (a, b) for n, a, b in
                    zip(('x', 'y', 'z'), v[:3], x[:3]) if abs(a - b) > EPS]
            if v[3] != x[3]:
                what.append('hp %d -> %d' % (v[3], x[3]))
            print('  thing %s at vanilla (%.2f, %.2f, %.2f) hp %d:  vanilla -> 2.x:  %s' %
                  ('doomednum %d' % names.get(x, -1), v[0], v[1], v[2], v[3], ', '.join(what)))
    for x in rest_x:
        if shown >= mx:
            return
        shown += 1
        print('  2.x only (doomednum %d): x=%.2f y=%.2f z=%.2f hp=%d' % ((names.get(x, -1),) + x))


def run(argv):
    args = [a for a in argv if not a.startswith('--')]
    opt = {}
    for i, a in enumerate(argv):
        if a in ('--lo', '--hi', '--max'):
            opt[a] = int(argv[i + 1])
            if argv[i + 1] in args:
                args.remove(argv[i + 1])
    if len(args) != 2:
        print(__doc__)
        return 2
    for f in args:
        if not os.path.exists(f) or os.path.getsize(f) == 0:
            print('missing or empty dump: %s' % f)
            return 2
    data = load(args[0], args[1], '--all-runs' in argv)
    if not data:
        print('empty dump (is DL_DUMP_SHOOTABLE=1 set, and chocolate built with the actors patch?)')
        return 2
    lo, hi = opt.get('--lo', 0), opt.get('--hi', 1 << 30)
    for key in sorted(data):
        if not lo <= key[1] <= hi:
            continue
        xl, vl, player = data[key]
        xs, vs, xl2 = diff_tic(xl, vl, player)
        if xs or vs:
            report(key, xs, vs, xl2, vl, opt.get('--max', 12))
            return 1
    print('actors in sync for %d tics' % len(data))
    return 0


def selftest():
    import os
    import tempfile
    d = tempfile.mkdtemp()
    v, x = os.path.join(d, 'v'), os.path.join(d, 'x')
    open(v, 'w').write('P 1 0 0 0 100 0 1\nM 1 10.0 10.0 0.0 20\nM 1 50.0 50.0 8.0 60\n'
                       'P 2 0 0 0 100 0 2\nM 2 10.0 10.0 0.0 20\nM 2 51.0 50.0 8.0 60\n')
    open(x, 'w').write('T 1 1\nM 1 0.0 0.0 0.0 100\nM 3004 10.0 10.0 0.0 20\nM 3001 50.0 50.0 8.0 60\n'
                       'T 2 2\nM 1 0.0 0.0 0.0 100\nM 3004 10.0 10.0 0.0 20\nM 3001 50.0 50.0 8.0 55\n')
    ok = run([x, v]) == 1 and run([x, v, '--hi', '1']) == 0
    open(x, 'w').write('T 1 1\nM 1 0.0 0.0 0.0 100\nM 3004 10.0 10.0 0.0 20\nM 3001 50.0 50.0 8.0 60\n'
                       'T 2 2\nM 1 0.0 0.0 0.0 100\nM 3004 10.0 10.0 0.0 20\nM 3001 51.0 50.0 8.0 60\n')
    ok = ok and run([x, v]) == 0
    print('selftest', 'ok' if ok else 'FAILED')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(selftest() if sys.argv[1:] == ['selftest'] else run(sys.argv[1:]))
