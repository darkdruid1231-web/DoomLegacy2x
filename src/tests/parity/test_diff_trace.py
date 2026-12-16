#!/usr/bin/env python3
"""Fast checks for diff_trace.py: field-only summary, trace diff, and bisect caps."""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, 'diff_trace.py')
PY = sys.executable


def run(args):
    p = subprocess.run([PY, SCRIPT] + args, capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr


def write(path, text):
    with open(path, 'w') as fh:
        fh.write(text)


def dump(tics, health_at=None):
    """tics is a list of (tic, health). A monster line is identical on every tic."""
    out = []
    for t, h in tics:
        out.append('T %d %d\n' % (t, t))
        out.append('M 1 10.0000 20.0000 0.0000 %d\n' % h)
        out.append('M 3004 30.0000 40.0000 0.0000 20\n')
    return ''.join(out)


def main():
    tmp = tempfile.mkdtemp(prefix='diff-trace-test-')
    a = os.path.join(tmp, 'a.txt')
    b = os.path.join(tmp, 'b.txt')
    rows = [(t, 100) for t in range(1, 11)]
    write(a, dump(rows))
    bad = list(rows)
    bad[6] = (7, 90)  # tic 7
    write(b, dump(bad))

    rc, out, err = run(['compare', a, b])
    assert rc == 1, (rc, out, err)
    assert 'tic 7' in out, out
    assert 'player.health: 100 vs 90' in out, out
    assert 'player.x' not in out, out
    assert 'm3004' not in out, out
    assert 'rng:' not in out, out

    rc, out, err = run(['compare', a, a])
    assert rc == 0, (rc, out, err)
    assert 'dumps agree over 10 tics (1..10)' in out, out

    ta = os.path.join(tmp, 'ta.txt')
    tb = os.path.join(tmp, 'tb.txt')
    write(ta, '# parity-trace 5:8 monsters=0\nRNG 5 1 10 A_Chase+0x10\nRNG 6 2 20 A_Chase+0x10\nDMG 7 player:1 - - 10 90\n')
    write(tb, '# parity-trace 5:8 monsters=0\nRNG 5 1 10 A_Chase+0x10\nRNG 6 2 21 A_Chase+0x14\nDMG 7 player:1 - - 10 80\n')
    rc, out, err = run(['compare', a, b, '--trace', ta, tb])
    assert rc == 1, (rc, out, err)
    assert 'player.health: 100 vs 90' in out, out
    assert '< RNG 6 2 20 A_Chase+0x10' in out, out
    assert '> RNG 6 2 21 A_Chase+0x14' in out, out
    assert 'DMG 7' not in out, out  # the first differing event is the RNG line, not the later damage

    one = os.path.join(tmp, 'one.txt')
    write(one, 'RNG 1 1 1 early\nRNG 7 2 2 at\nRNG 20 3 3 late\n')
    rc, out, err = run(['compare', a, b, '--trace', one])
    assert rc == 1, (rc, out, err)
    assert 'trace tic 6..8:' in out, out
    assert 'RNG 7 2 2 at' in out, out
    assert 'early' not in out and 'late' not in out, out

    fake = os.path.join(tmp, 'fake.py')
    write(fake, '''import sys
side, maxtics, dump, record = sys.argv[1:]
maxtics = int(maxtics)
open(record, "a").write("%s %d\\n" % (side, maxtics))
lines = []
for t in range(1, maxtics + 1):
    h = 90 if side == "b" and t >= 7 else 100
    lines.append("T %d %d\\n" % (t, t))
    lines.append("M 1 10.0000 20.0000 0.0000 %d\\n" % h)
    lines.append("M 3004 30.0000 40.0000 0.0000 20\\n")
open(dump, "w").write("".join(lines))
''')
    record = os.path.join(tmp, 'probes.txt')
    writer = os.path.join(tmp, 'write_trace.py')
    write(writer, '''import sys
path, lo, hi = sys.argv[1:]
open(path, "w").write("# parity-trace %s:%s monsters=0\\nRNG %s 1 9 site\\nRNG %s 2 8 site\\n" % (lo, hi, lo, hi))
''')
    cmd_a = '%s %s a {maxtics} {dump} %s' % (PY, fake, record)
    cmd_b = '%s %s b {maxtics} {dump} %s' % (PY, fake, record)
    trace_cmd = '%s %s {trace} {lo} {hi}' % (PY, writer)
    rc, out, err = run(['bisect', '--hi', '30', '--cmd-a', cmd_a, '--cmd-b', cmd_b, '--trace-cmd', trace_cmd])
    assert rc == 1, (rc, out, err)
    assert 'first mismatch at tic 7' in out, out
    assert 'player.health: 100 vs 90' in out, out
    assert 'trace tic 6..8:' in out, out
    assert 'RNG 6 1 9 site' in out, out
    assert 'RNG 8 2 8 site' in out, out
    probed = []
    with open(record) as fh:
        for ln in fh:
            probed.append(int(ln.split()[1]))
    assert probed, 'no probes recorded'
    assert max(probed) < 30, probed
    assert 30 not in probed, probed
    assert 7 in probed, probed

    print('diff_trace tests ok')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except AssertionError as e:
        sys.stderr.write('FAIL: %s\n' % (e,))
        sys.exit(1)
