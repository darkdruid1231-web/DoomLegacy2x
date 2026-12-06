#!/usr/bin/env python3
"""Compare two -statedump logs and report where the games first diverge.

Usage: statediff.py A.log B.log [--context N] [--max N]
                    [--flags] [--sprites] [--ignore-type N ...] [--ignore-event REGEX ...]

Engine-specific noise is ignored by default when comparing different engines:
  - actor flag bits (mobj flag layouts differ between 1.x and 2.x)  -> use --flags to compare
  - sprite/frame indices (can differ with DeHacked extensions)       -> use --sprites to compare
Use --ignore-type for actor types spawned from random numbers (e.g. script dust/sparkle
effects) and --ignore-event for script calls that legitimately differ, e.g. '^fs (rnd|prnd)\\('.

Reports, in order of usefulness:
  1. D (table) differences: DeHacked / ActorInfo / state table mismatches.
  2. First divergent map tic (actor count, actor hash, sector hash).
  3. First divergent events (script calls, spawns, teleports, script errors).
  4. If a full snapshot exists at/after that tic in both logs, which actors or
     sectors differ.

Exit status: 0 if logs agree, 1 if they diverge, 2 on usage error.
"""
import argparse
import re
import sys
from collections import Counter, defaultdict


def load(path):
    tics = {}                      # tic -> (nactors, ahash, shash)
    events = []                    # (tic, text)
    tables = {}                    # key -> rest of line
    actors = defaultdict(list)     # tic -> [tuple]
    sectors = defaultdict(dict)    # tic -> {index: tuple}
    with open(path, errors="replace") as f:
        for line in f:
            line = line.rstrip("\n")
            if not line or line.startswith("#"):
                continue
            parts = line.split(" ")
            k = parts[0]
            if k == "T":
                tics[int(parts[1])] = tuple(parts[2:5])
            elif k == "E":
                events.append((int(parts[1]), " ".join(parts[2:])))
            elif k == "D":
                key = (parts[1], parts[2])
                tables[key] = " ".join(parts[3:])
            elif k == "A":
                actors[int(parts[1])].append(tuple(parts[2:]))
            elif k == "S":
                sectors[int(parts[1])][int(parts[2])] = tuple(parts[3:])
    return dict(tics=tics, events=events, tables=tables, actors=actors, sectors=sectors)


def diff_tables(a, b, limit):
    keys = sorted(set(a["tables"]) | set(b["tables"]), key=lambda k: (k[0], int(k[1])))
    bad = [k for k in keys if a["tables"].get(k) != b["tables"].get(k)]
    if not bad:
        if keys:
            print("tables: identical (%d entries)" % len(keys))
        return False
    print("tables: %d differing entries" % len(bad))
    for k in bad[:limit]:
        print("  %s %s\n    A: %s\n    B: %s" % (k[0], k[1], a["tables"].get(k), b["tables"].get(k)))
    return True


def diff_ticks(a, b):
    common = sorted(set(a["tics"]) & set(b["tics"]))
    for t in common:
        if a["tics"][t] != b["tics"][t]:
            return t
    return None


def diff_events(a, b, ctx, limit, ignore=()):
    ea, eb = a["events"], b["events"]
    if ignore:
        ea = [e for e in ea if not any(r.search(e[1]) for r in ignore)]
        eb = [e for e in eb if not any(r.search(e[1]) for r in ignore)]
    n = min(len(ea), len(eb))
    first = next((i for i in range(n) if ea[i] != eb[i]), None)
    if first is None and len(ea) == len(eb):
        print("events: identical (%d)" % len(ea))
        return False
    if first is None:
        first = n
    print("events: first divergence at event #%d (A has %d, B has %d)" % (first, len(ea), len(eb)))
    lo = max(0, first - ctx)
    for i in range(lo, min(first + limit, max(len(ea), len(eb)))):
        la = "%d %s" % ea[i] if i < len(ea) else "<none>"
        lb = "%d %s" % eb[i] if i < len(eb) else "<none>"
        mark = "  " if i < first else ">>"
        print("%s #%d\n     A: %s\n     B: %s" % (mark, i, la, lb))
    # Multiset summary helps when order merely differs.
    ca = Counter(t.split("(")[0] if t.startswith("fs ") else t.split(" ")[0] for _, t in ea)
    cb = Counter(t.split("(")[0] if t.startswith("fs ") else t.split(" ")[0] for _, t in eb)
    only = {k: (ca[k], cb[k]) for k in set(ca) | set(cb) if ca[k] != cb[k]}
    if only:
        print("event kinds with different counts (A, B):")
        for k, v in sorted(only.items()):
            print("  %-28s %d vs %d" % (k, v[0], v[1]))
    return True


def first_snapshot_divergence(a, b, args):
    """Compare every snapshot both logs have; return the first tic whose filtered
    actors/sectors differ (None if all equal)."""
    for t in sorted(set(a["actors"]) & set(b["actors"])):
        if filt_actors(a, t, args) != filt_actors(b, t, args):
            return t
        if a["sectors"][t] != b["sectors"][t]:
            return t
    return None


def filt_actors(log, t, args):
    out = Counter()
    for rec in log["actors"][t]:
        if int(rec[1]) in args.ignore_type:
            continue
        r = list(rec)
        if not args.flags:
            r[7] = "-"
        if not args.sprites:
            r[8] = r[9] = "-"
        out[tuple(r)] += 1
    return out


def diff_snapshot(a, b, tic, limit, args=None):
    cands = sorted(t for t in set(a["actors"]) & set(b["actors"]) if t >= tic)
    if not cands:
        cands = sorted(set(a["actors"]) & set(b["actors"]))
        cands = [t for t in cands if t <= tic][-1:]
    if not cands:
        print("snapshot: none in common near tic %d (use a smaller -dumpevery)" % tic)
        return
    t = cands[0]
    print("snapshot at tic %d:" % t)
    ca, cb = filt_actors(a, t, args), filt_actors(b, t, args)
    only_a, only_b = ca - cb, cb - ca
    names = ("kind", "type", "x", "y", "z", "yaw", "hp", "flags", "sprite", "frame", "sector")
    for label, c in (("only in A", only_a), ("only in B", only_b)):
        if c:
            print("  actors %s (%d):" % (label, sum(c.values())))
            for rec, n in list(c.items())[:limit]:
                print("    x%d %s" % (n, " ".join("%s=%s" % kv for kv in zip(names, rec))))
    sa, sb = a["sectors"][t], b["sectors"][t]
    bad = [i for i in sorted(set(sa) | set(sb)) if sa.get(i) != sb.get(i)]
    if bad:
        print("  sectors differing: %d (floor ceiling light special)" % len(bad))
        for i in bad[:limit]:
            print("    sector %d\n      A: %s\n      B: %s" % (i, sa.get(i), sb.get(i)))
    if not (only_a or only_b or bad):
        print("  actors and sectors identical in this snapshot")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--context", type=int, default=3)
    ap.add_argument("--max", type=int, default=10)
    ap.add_argument("--flags", action="store_true", help="compare actor flag bits")
    ap.add_argument("--sprites", action="store_true", help="compare sprite/frame indices")
    ap.add_argument("--ignore-type", type=int, action="append", default=[],
                    help="ignore actors of this type in snapshots (repeatable)")
    ap.add_argument("--ignore-event", action="append", default=[],
                    help="regex of event text to ignore (repeatable)")
    args = ap.parse_args()
    args.ignore_type = set(args.ignore_type)
    ignore = [re.compile(r) for r in args.ignore_event]

    a, b = load(args.a), load(args.b)
    if not a["tics"] or not b["tics"]:
        print("one of the logs has no T lines; was -statedump used?", file=sys.stderr)
        return 2

    diverged = diff_tables(a, b, args.max)
    t = diff_ticks(a, b)
    if t is None:
        print("tics: identical over %d common tics" % len(set(a["tics"]) & set(b["tics"])))
    else:
        diverged = True
        print("tics: first divergence at map tic %d\n  A: %s\n  B: %s" % (t, a["tics"][t], b["tics"][t]))
        print("  (fields: nactors actorhash sectorhash)")
    diverged |= diff_events(a, b, args.context, args.max, ignore)
    st = first_snapshot_divergence(a, b, args)
    if st is None:
        print("snapshots: identical in all %d common snapshots (after filtering)"
              % len(set(a["actors"]) & set(b["actors"])))
    else:
        diverged = True
        print("snapshots: first divergence at tic %d" % st)
        diff_snapshot(a, b, st, args.max, args)
    return 1 if diverged else 0


if __name__ == "__main__":
    sys.exit(main())
