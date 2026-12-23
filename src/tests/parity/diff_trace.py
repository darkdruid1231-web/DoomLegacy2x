#!/usr/bin/env python3
"""Diff 1x/2x state dumps and parity traces, and cap replays at the first mismatch.

State-dump lines are the headless format (include/headless.h):

    T <maptic> <rndindex>
    M <doomednum> <x> <y> <z> <health>

Trace lines (only while -tracedemo is hot) look like:

    RNG  <tic> <index> <value> <caller>
    DMG  <tic> <target> <source> <inflictor> <damage> <health>
    AIM  <tic> <shooter> <slope> <sine> <hit>
    LATK <tic> <shooter> <sine> <hit> <damage>
    MOVE <tic> <who> <x0> <y0> <x1> <y1> <ok> <line> <thing>
    SLIDE <tic> <who> <x0> <y0> <x1> <y1> <ok> <line> <thing>

compare   print only the fields that differ on the first mismatched tic.
          With two trace logs, also print the first trace line that differs.
          With one trace log, print that log for the mismatch tic +/- --around
          (default 1, so three tics).
bisect    run both commands with -maxtics-style caps, exponential then binary,
          and stop once the first mismatched tic is known. Never asks for more
          tics than that probe needs, so a divergence at tic 40 does not replay
          a 2000-tic demo.
watch     start both replays at --hi and kill them as soon as a flushed tic
          differs. Needs the engines to fflush the dump each tic (2.x headless
          does). 1x may buffer until it exits; use bisect for that side.

Command placeholders: {maxtics} {dump} {lo} {hi} {trace}

Exit 0 when the dumps agree, 1 when they diverge, 2 on a usage or run error.
"""
import argparse
import os
import signal
import subprocess
import sys
import tempfile
import time


def load_dump(path):
    """First map segment only. A death restart sends the tic number back to 1;
    keeping the last line per tic would hide the real first mismatch."""
    tics = {}
    cur = None
    last = None
    with open(path) as fh:
        for ln in fh:
            p = ln.split()
            if not p:
                continue
            if p[0] == 'T' and len(p) >= 3:
                t = int(p[1])
                if last is not None and t <= last:
                    break
                last = t
                cur = t
                tics[cur] = {'rnd': int(p[2]), 'm': []}
            elif p[0] == 'M' and cur is not None and len(p) >= 6:
                tics[cur]['m'].append((int(p[1]), float(p[2]), float(p[3]), float(p[4]), int(p[5])))
    for t in tics.values():
        t['m'].sort()
    return tics


def load_trace(path):
    events = []
    with open(path) as fh:
        for ln in fh:
            ln = ln.rstrip('\n')
            if not ln or ln.startswith('#'):
                continue
            p = ln.split()
            if len(p) < 2:
                continue
            try:
                tic = int(p[1])
            except ValueError:
                continue
            events.append((tic, ln))
    return events


def actor_label(rows, i):
    num = rows[i][0]
    k = sum(1 for r in rows[:i] if r[0] == num)
    if num == 1:
        nplayers = sum(1 for r in rows if r[0] == 1)
        return 'player' if nplayers == 1 else 'player#%d' % k
    return 'm%d#%d' % (num, k)


def tic_diffs(ta, tb, tol):
    """Only the fields that differ. Empty when the tic matches."""
    out = []
    if ta['rnd'] != tb['rnd']:
        out.append('rng: %d vs %d' % (ta['rnd'], tb['rnd']))
    am, bm = ta['m'], tb['m']
    if len(am) != len(bm):
        out.append('actors: %d vs %d' % (len(am), len(bm)))
    for i, (a, b) in enumerate(zip(am, bm)):
        lab = actor_label(am, i)
        if a[0] != b[0]:
            out.append('%s.type: %d vs %d' % (lab, a[0], b[0]))
        for name, ia, ib in (('x', a[1], b[1]), ('y', a[2], b[2]), ('z', a[3], b[3])):
            if abs(ia - ib) > tol:
                out.append('%s.%s: %.4f vs %.4f' % (lab, name, ia, ib))
        if a[4] != b[4]:
            out.append('%s.health: %d vs %d' % (lab, a[4], b[4]))
    return out


def first_mismatch(a, b, tol):
    """First tic present on only one side, or the first tic whose fields differ."""
    for t in sorted(set(a) | set(b)):
        if t not in a or t not in b:
            side = 'left' if t not in a else 'right'
            return t, ['missing on %s' % side]
        diffs = tic_diffs(a[t], b[t], tol)
        if diffs:
            return t, diffs
    return None, []


def print_tic(tic, diffs):
    print('tic %d' % tic)
    for d in diffs:
        print('  %s' % d)


def print_trace(traces, tic, around):
    """traces is a list of one or two event lists. Prints the first differing
    event, or the narrow window around tic when only one log is present."""
    if not traces:
        return
    if len(traces) == 1:
        lo = max(0, tic - around)
        hi = tic + around
        rows = [ln for t, ln in traces[0] if lo <= t <= hi]
        print('trace tic %d..%d:' % (lo, hi))
        cap = 40
        for ln in rows[:cap]:
            print('  %s' % ln)
        if len(rows) > cap:
            print('  ... %d more' % (len(rows) - cap))
        if not rows:
            print('  (no events in this window)')
        return
    a, b = traces
    n = min(len(a), len(b))
    for i in range(n):
        if a[i][1] != b[i][1]:
            print('trace:')
            print('  < %s' % a[i][1])
            print('  > %s' % b[i][1])
            return
    if len(a) != len(b):
        extra = a[n][1] if len(a) > len(b) else b[n][1]
        side = '<' if len(a) > len(b) else '>'
        print('trace:')
        print('  %s %s' % (side, extra))
        return
    print('trace: no differing event')


def report(dump_a, dump_b, tol, trace_paths, around):
    a, b = load_dump(dump_a), load_dump(dump_b)
    if not a and not b:
        print('no tics in either dump')
        return 2
    tic, diffs = first_mismatch(a, b, tol)
    if tic is None:
        common = sorted(set(a) & set(b))
        if not common:
            print('no common tics')
            return 1
        print('dumps agree over %d tics (%d..%d)' % (len(common), common[0], common[-1]))
        return 0
    print_tic(tic, diffs)
    traces = [load_trace(p) for p in trace_paths if p]
    print_trace(traces, tic, around)
    return 1


def subst(cmd, **kw):
    for k, v in kw.items():
        cmd = cmd.replace('{%s}' % k, '' if v is None else str(v))
    return cmd


def run_cmd(cmd, timeout):
    subprocess.run(cmd, shell=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                   timeout=timeout)


def bisect(args):
    for label, cmd in (('cmd-a', args.cmd_a), ('cmd-b', args.cmd_b)):
        if '{maxtics}' not in cmd or '{dump}' not in cmd:
            print('%s must contain {maxtics} and {dump}' % label)
            return 2
    probes = []
    work = tempfile.mkdtemp(prefix='diff-trace-')
    da = os.path.join(work, 'a.txt')
    db = os.path.join(work, 'b.txt')

    def passes(n):
        probes.append(n)
        for path in (da, db):
            if os.path.exists(path):
                os.remove(path)
        kw = dict(maxtics=n, lo=1, hi=n, trace='')
        try:
            run_cmd(subst(args.cmd_a, dump=da, **kw), args.timeout)
            run_cmd(subst(args.cmd_b, dump=db, **kw), args.timeout)
        except subprocess.TimeoutExpired:
            print('probe maxtics=%d timed out' % n)
            raise SystemExit(2)
        if not os.path.isfile(da) or not os.path.isfile(db) or os.path.getsize(da) == 0 or os.path.getsize(db) == 0:
            print('probe maxtics=%d produced no dump' % n)
            raise SystemExit(2)
        tic, _diffs = first_mismatch(load_dump(da), load_dump(db), args.tol)
        return tic is None or tic > n

    hi = args.hi
    lo_ok = 0
    fail_at = None
    n = 1
    while n < hi:
        if passes(n):
            lo_ok = n
            n *= 2
        else:
            fail_at = n
            break
    else:
        if passes(hi):
            print('probes: %s' % ' '.join(str(p) for p in probes))
            return report(da, db, args.tol, [], args.around)
        fail_at = hi

    left, right = lo_ok + 1, fail_at
    while left < right:
        mid = (left + right) // 2
        if passes(mid):
            left = mid + 1
        else:
            right = mid
    tic = left
    # One last capped run so the report is exactly that tic, not an earlier probe.
    passes(tic)
    print('first mismatch at tic %d' % tic)
    print('probes: %s' % ' '.join(str(p) for p in probes))
    traces = []
    if args.trace_cmd:
        if '{trace}' not in args.trace_cmd:
            print('trace-cmd must contain {trace}')
            return 2
        lo = max(0, tic - args.around)
        hiw = tic + args.around
        tpath = os.path.join(work, 'trace.txt')
        dpath = os.path.join(work, 'trace-dump.txt')
        try:
            run_cmd(subst(args.trace_cmd, maxtics=hiw + 1, dump=dpath, lo=lo, hi=hiw, trace=tpath),
                    args.timeout)
        except subprocess.TimeoutExpired:
            print('trace rerun timed out')
            return 2
        if os.path.isfile(tpath):
            traces = [tpath]
    rc = report(da, db, args.tol, traces, args.around)
    # report() prints "tic N" again; the search line above is the cap summary.
    return rc


def watch(args):
    for label, cmd in (('cmd-a', args.cmd_a), ('cmd-b', args.cmd_b)):
        if '{dump}' not in cmd:
            print('%s must contain {dump}' % label)
            return 2
    for path in (args.dump_a, args.dump_b):
        if os.path.exists(path):
            os.remove(path)
    kw = dict(maxtics=args.hi, dump=None, lo=1, hi=args.hi, trace='')
    cmds = [
        subst(args.cmd_a, dump=args.dump_a, **kw),
        subst(args.cmd_b, dump=args.dump_b, **kw),
    ]
    procs = []
    for cmd in cmds:
        procs.append(subprocess.Popen(cmd, shell=True, stdout=subprocess.DEVNULL,
                                      stderr=subprocess.DEVNULL, start_new_session=True))
    deadline = time.time() + args.timeout
    tic = None
    try:
        while time.time() < deadline:
            alive = [p.poll() is None for p in procs]
            if all(os.path.isfile(p) and os.path.getsize(p) > 0 for p in (args.dump_a, args.dump_b)):
                settled = []
                for path, is_alive in zip((args.dump_a, args.dump_b), alive):
                    tics = load_dump(path)
                    # The last tic may still be receiving actor lines. A tic the
                    # other engine has not flushed yet is not a mismatch.
                    if is_alive and tics:
                        del tics[max(tics)]
                    settled.append(tics)
                if any(alive):
                    found = None
                    for t in sorted(set(settled[0]) & set(settled[1])):
                        if tic_diffs(settled[0][t], settled[1][t], args.tol):
                            found = t
                            break
                else:
                    found, _diffs = first_mismatch(settled[0], settled[1], args.tol)
                if found is not None:
                    tic = found
                    break
            if not any(alive):
                break
            time.sleep(0.05)
    finally:
        for p in procs:
            if p.poll() is None:
                try:
                    os.killpg(p.pid, signal.SIGTERM)
                except OSError:
                    p.terminate()
        for p in procs:
            try:
                p.wait(timeout=5)
            except subprocess.TimeoutExpired:
                try:
                    os.killpg(p.pid, signal.SIGKILL)
                except OSError:
                    p.kill()
    if not os.path.isfile(args.dump_a) or not os.path.isfile(args.dump_b):
        print('watch: a dump was not written')
        return 2
    if tic is not None:
        print('stopped after tic %d' % tic)
    return report(args.dump_a, args.dump_b, args.tol, args.trace or [], args.around)


def main(argv):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--tol', type=float, default=0.01)
    p.add_argument('--around', type=int, default=1, help='tics of one-sided trace to show on each side')
    sub = p.add_subparsers(dest='cmd')

    c = sub.add_parser('compare', help='diff two dumps and optional trace logs')
    c.add_argument('dump_a')
    c.add_argument('dump_b')
    c.add_argument('--trace', nargs='+', default=[], help='one trace, or one per engine')

    b = sub.add_parser('bisect', help='cap both replays at the first mismatched tic')
    b.add_argument('--hi', type=int, required=True)
    b.add_argument('--cmd-a', required=True)
    b.add_argument('--cmd-b', required=True)
    b.add_argument('--trace-cmd', default='', help='rerun once over the mismatch window; must contain {trace}')
    b.add_argument('--timeout', type=int, default=120)

    w = sub.add_parser('watch', help='kill both replays when a flushed tic differs')
    w.add_argument('--hi', type=int, required=True)
    w.add_argument('--cmd-a', required=True)
    w.add_argument('--cmd-b', required=True)
    w.add_argument('--dump-a', required=True)
    w.add_argument('--dump-b', required=True)
    w.add_argument('--trace', nargs='+', default=[])
    w.add_argument('--timeout', type=int, default=120)

    args = p.parse_args(argv)
    if args.cmd == 'compare':
        if len(args.trace) > 2:
            print('compare takes one or two --trace logs')
            return 2
        return report(args.dump_a, args.dump_b, args.tol, args.trace, args.around)
    if args.cmd == 'bisect':
        return bisect(args)
    if args.cmd == 'watch':
        return watch(args)
    p.print_help()
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
