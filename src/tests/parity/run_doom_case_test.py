#!/usr/bin/env python3
"""Doom cases the shareware demos do not cover: thinker order when a monster is listed before the
player start, deathmatch starts, a version 148 demo, and crusher blood.

Usage: run_doom_case_test.py <order-sp|order-coop|order-dm|order-148|crush> <DOOM1.WAD> <2x dir>
Compares with the recording of 1.48.18, or runs it (see ref1x.py).
"""
import os
import sys

import dltest
import ref1x

CASE = dltest.arg(1)
iwad, d1, d2 = ref1x.need(dltest.arg(2), dltest.arg(3))
W = dltest.workdir()


def path(name):
    return os.path.join(W, name)


# players in the demo, tics, forward move, map kind, deathmatch
CASES = {
    "order-sp": ([0], 50, 25, "order", 0),
    "order-coop": ([0, 1], 50, 25, "order", 0),
    "order-dm": ([0], 79, 25, "order", 1),
    "order-148": ([0], 50, 0, "order", 0),
    "crush": ([0], 150, -20, "crush", 0),
}
if CASE not in CASES:
    dltest.fail("unknown case")
players, TICS, forward, kind, deathmatch = CASES[CASE]
header = bytes([109, 2, 1, 1, deathmatch, 0, 0, 0, 0]) + bytes(1 if i in players else 0 for i in range(4))
tic = bytes([forward & 0xFF, 0, 0, 0])
dltest.write(path("casedemo.lmp"), header + tic * (TICS * len(players)) + bytes([0x80]))
if dltest.run(dltest.script("mk_doom_case_wad.py", iwad, kind, path("map.wad")), log=path("mk.log")) != 0:
    dltest.fail("no test map\n" + dltest.read(path("mk.log")))

one = ["-file", ref1x.LEGACY, "map.wad"]
DEMO = "casedemo"
if CASE == "order-148":
    # 1.48.18 writes the version 148 header.  DL_MAXTICS ends the recording.
    ref1x.play("order-148-lump", d1, iwad,
               one + ["-warp", "1", "1", "-skill", "3", "-record", "order148", "-nosound", "-nodraw"],
               cwd=W, limit=20, hooks={"DL_MAXTICS": 12}, files=[path("order148.lmp")])
    if not dltest.read(path("order148.lmp")):
        dltest.fail("version 148 demo was not recorded")
    DEMO = "order148"

ref1x.play(CASE, d1, iwad, one + ["-nosound", "-nodraw", "-timedemo", DEMO], cwd=W, limit=40,
           hooks={"DL_MAXTICS": TICS}, outputs={"DL_STATEDUMP": path("s1.txt")})
dltest.run([dltest.exe(d2), "-headless", "-maxtics", TICS, "-statedump", "s2.txt", "-iwad", iwad,
            "-file", dltest.legacy_wad(d2), "map.wad", "-nosound", "-playdemo", DEMO],
           cwd=W, limit=40, env=dltest.environment(headless=False))
if not (dltest.read(path("s1.txt")) and dltest.read(path("s2.txt"))):
    dltest.fail("missing dump")
code, said = dltest.output(dltest.script("compare_dumps.py", path("s1.txt"), path("s2.txt"), "--tol", "1.0"))
print(said, end="")
if code != 0:
    sys.exit(1)

if CASE == "crush":
    hurt = paused = False
    previous = None
    for line in dltest.lines(path("s1.txt")):
        if line.startswith("M 1 "):
            health = int(line.split()[5])
            if health < 100:
                hurt = True
            if previous is not None and health == previous and health < 100:
                paused = True
            previous = health
    if not hurt:
        dltest.fail("crusher never damaged the player")
    if not paused:
        dltest.fail("crusher never paused")
    print("crusher damaged the player and paused")


def first_tic(name):
    actors, rnd = [], None
    for line in dltest.lines(path(name)):
        field = line.split()
        if not field:
            continue
        if field[0] == "T":
            if rnd is not None:
                break
            rnd = int(field[2])
        elif field[0] == "M" and rnd is not None:
            actors.append((int(field[1]), float(field[2]), float(field[3])))
    return rnd, actors


if CASE == "order-dm":
    r1, a1 = first_tic("s1.txt")
    r2, a2 = first_tic("s2.txt")
    if r1 != r2:
        dltest.fail("spawn RNG %s (1x) vs %s (2x)" % (r1, r2))
    # 1.x dumps in thinker order: the monster was listed before the deathmatch spawn.
    if [n for n, _, _ in a1][:2] != [3004, 1]:
        dltest.fail("1x thinker order %s" % [n for n, _, _ in a1])
    found = [a for a in a2 if a[0] == 1]
    if not found or abs(found[0][2] - (-3500.0)) > 1.0:
        dltest.fail("2x player is not on a deathmatch start %s" % found)
    print("deathmatch spawn RNG %d, player on a deathmatch start" % r1)

if CASE == "order-148":
    def rng_at(name, wanted):
        for line in dltest.lines(path(name)):
            field = line.split()
            if field and field[0] == "T" and int(field[1]) == wanted:
                return int(field[2])
        return None

    a, b = rng_at("s1.txt", 9), rng_at("s2.txt", 9)
    if a is None or b is None or a != b:
        dltest.fail("tic 9 RNG %s (1x) vs %s (2x)" % (a, b))
    print("version 148 tic 9 RNG %d" % a)
