#!/usr/bin/env python3
"""Assault between two players on one screen, in a corridor with two goals and a gate before each (mk_assault_wad.py).

rules   blue waits behind the gate, takes the goals in their order, each opens the way to the next; both start afresh
        with changed places; red gets the time that blue needed and what it takes to
        finish in the ring, does less, and blue wins; the next level starts.
fight   who falls waits, the defenders longer; what a third of the work has done stays done.
leash   a level without marks: the goals are on the way to its exit, the last one there, and the attackers stay
        at their start until the attack begins.
save    a game saved while a goal is being taken goes on from there.
bots    bots play it alone: the defenders stand around the goal when the attack begins, both sides take some.
drop    the weapon of whoever is fragged lies there for a while, if that is asked for.
regroup after a goal has fallen, a barrier holds the attackers and their shots up, and lets the defenders through; the clock waits.
storeys bots swim through deep water, climb to a goal on a floor in the air, and take the one right below it.
levels  the game finds goals on any level, the same ones each time and not close together.
dam     our own level (tools/assault_maps): the gates hold everybody until the attack, all pictures are there, bots of both
        sides take goals, and it is played again after the match.

Usage: run_assault.py <IWAD> <dir with doomlegacy and legacy.wad> <rules|fight|leash|save|bots|arms|drop|regroup|storeys|levels|dam>
"""
import os
import re
from collections import namedtuple

import dltest

iwad, build = dltest.need_game(dltest.arg(1), dltest.arg(2))
HOW = dltest.arg(3)
work = dltest.workdir()
episodes = b"E1M1\0" in open(iwad, "rb").read()
corridor = os.path.join(work, "corridor.wad")
if dltest.run(dltest.script("mk_assault_wad.py", corridor, "E1M1,E1M2" if episodes else "MAP01,MAP02",
                            *([{"leash": "plain", "regroup": "barrier"}.get(HOW, HOW)] if HOW in ("leash", "regroup", "storeys") else []))) != 0:
    dltest.fail("no map for assault")

READY, FIGHT, CHANGE, OVER = range(4)
OPEN, FIRST, SECOND, DRAW = range(4)
# blue is player 1
JOIN = "wait:20 pad:1:on wait:5 pad:1:a wait:3 pad:2:on wait:5 pad:2:start wait:20 do:side=blue wait:10 "
SHORT = ["+assaultready", "3", "+assaulttake", "2", "+assaulttime", "1", "+assaultregroup", "0"]
Tic = namedtuple("Tic", "phase round next clock used work result goals defend men arms things hold")


def go(player, tics, rest=0):
    return "pad:%d:ly:-32768 wait:%d pad:%d:ly:0 wait:%d " % (player, tics, player, 12 + rest)


def play(args, name="dump.txt"):
    """What the game said, and every tic: the match, and the men as (x, y, health, z)."""
    dump, home = os.path.join(work, name), os.path.join(work, "home")
    os.makedirs(home, exist_ok=True)
    code = dltest.run([dltest.exe(build), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(build)] + args +
                      ["-nomonsters", "+deathmatch", "1", "+teamplay", "Sides", "+assault", "1", "-statedump", dump],
                      cwd=work, log=os.path.join(work, "log.txt"), limit=100, env=dltest.environment(home))
    said = dltest.read(os.path.join(work, "stdout.txt"), os.path.join(work, "log.txt"))
    if code != 0:
        print(said[-3000:])
        dltest.fail("the game ended with %d" % code)
    tics = []
    for block in dltest.blocks(dump):
        men, goals, arms, things, found = [], [], [], [], None
        for line in block.splitlines():
            f = line.split()
            if line.startswith("M assault "):
                found = [int(v) for v in f[2:]]
            elif line.startswith("M post "):
                goals.append([int(v) for v in f[3:9]])  # owner, taker, work, x, y, z
            elif line.startswith("M arms "):
                arms.append([int(v) for v in f[2:]])  # player, side, health, weapon, its ammunition, all weapons as bits
            elif f[0] == "M" and f[1].isdigit():
                men.append((float(f[2]), float(f[3]), int(f[5]), float(f[4])))
                if f[1] != "1":
                    things.append(line)
        if not found:
            dltest.fail("no match on the map")
        phase, rnd, now, clock, used, result, n = found[:7]
        if len(goals) != n:
            dltest.fail("not as many posts as goals")
        tics.append(Tic(phase, rnd, now, clock, used, goals[now][2] if now < n else 0, result, [tuple(g[3:]) for g in goals],
                        [tuple(found[7 + 2 * i:9 + 2 * i]) for i in range(n)], men, arms, things, found[-1]))
    return said, tics


def corridor_with(keys, *args):
    return play([corridor, "-warp", "1", "-maxtics", "12000", "-keys", JOIN + keys + " quit"] + list(args))


def changes(values):
    return [x for i, x in enumerate(values) if not i or x != values[i - 1]]


def expect(ok, what):
    if not ok:
        dltest.fail(what)


# a run of n tics is 16.66 n + 83 units.  At the gate, and it has opened
GATE = go(1, 12, 60)

if HOW == "rules":
    said, tics = corridor_with(
        # blue takes both goals
        GATE + go(1, 14, 100) + go(1, 29, 110)
        # change places: now red takes one, and gets there so late that the time is up before it falls
        + "wait:520 " + go(2, 12, 282) + go(2, 14, 1050), *SHORT, "+intermissiontime", "2")
    story = changes([(t.phase, t.round, t.next, t.result) for t in tics])
    print(story, [t.used for t in tics if t.phase == CHANGE][:1])
    expect(story[:8] == [(READY, 0, 0, 0), (FIGHT, 0, 0, 0), (FIGHT, 0, 1, 0), (CHANGE, 0, 2, 0), (READY, 1, 0, 0), (FIGHT, 1, 0, 0),
                         (FIGHT, 1, 1, 0), (OVER, 1, 1, FIRST)], "the match went in another way")
    shut = [t for t in tics if t.phase == READY]
    expect(len([t for t in shut if t.round == 0][:200]) >= 104 and max(m[0] for t in shut[:104] for m in t.men[:1]) < 256, "the gate was open")
    blue = next(t for t in tics if t.phase == CHANGE).used
    clock = next(t for t in tics if t.phase == FIGHT and t.round == 1).clock
    expect(clock == blue, "red gets %d tics and blue needed %d" % (clock, blue))
    late = [t for t in tics if t.phase == FIGHT and not t.clock]
    print("red had", clock, "and", len(late), "more")
    expect(10 < len(late) < 75 and late[-1].used - clock == len(late) - 1, "no last chance")
    expect([t.things for t in tics if t.round == 0][2] == [t.things for t in tics if t.round == 1][2], "the map is not as it was")
    first = next(t for t in tics if t.round == 1 and len(t.men) == 2)
    expect(sorted((m[0], m[1]) for m in first.men) == [(64, 256), (740, 400)], "they begin the second round at " + str(first.men))
    for line in ("Blue attacks", "took goal 1", "took goal 2", "Blue took every goal", "Red attacks", "Blue wins"):
        expect(line in said, "no news: " + line)
    expect(said.count("Loading map") == 3 and story[8] == (READY, 0, 0, 0), "the next level did not start from nothing")
elif HOW == "fight":
    said, tics = corridor_with(
        # a part of the first goal, and out of the ring again; then both fall and want to come back
        GATE + go(1, 14, 10) + go(1, 10, 90) + "do:kill=1 wait:1 do:kill=2 "
        + "pad:1:+a pad:2:+a wait:2 pad:1:-a pad:2:-a wait:2 " * 90, *SHORT)
    works = [t.work for t in tics]
    print(changes(works)[-3:], max(works))
    expect(max(works) > works[-1] and works[-1] in (420, 840), "a third of the work does not stay: %d of %d" % (works[-1], max(works)))
    alive = [sum(1 for m in t.men if m[2] > 0) for t in tics]
    fell = max(i for i in range(1, len(alive)) if alive[i] == 0 and alive[i - 1]) - 1
    back = [next(i for i in range(fell + 3, len(alive)) if alive[i] >= n) - fell for n in (1, 2)]
    print("back after", back)
    expect(all(415 <= b < 435 for b in back), "they are back after %s tics" % back)
elif HOW == "leash":
    said, tics = corridor_with(go(1, 40, 60) + go(1, 20, 60) + "do:kill=2 " + go(1, 31, 60),  # red would stand in the ring
                               "+assaultready", "4", "+assaulttake", "1", "+assaultgoals", "2", "+assaultregroup", "0")
    print(tics[0].goals, tics[0].defend)
    expect(len(tics[0].goals) == 2 and tics[0].goals[1][0] > 1250 and 400 < tics[0].goals[0][0] < 1000, "the goals are at " + str(tics[0].goals))
    far = max(m[0] for t in tics if t.phase == READY for m in t.men if m[0] < 700)
    expect(250 < far < 330, "blue got to x %d before the attack" % far)
    expect("wins" not in said and "Blue took every goal" in said, "the last goal was not taken")
elif HOW == "save":
    said, tics = corridor_with(GATE + go(1, 14) + "do:save=0=GOAL wait:200 do:load=0 wait:300 ", *SHORT)
    story = changes([(t.phase, t.next) for t in tics])
    works = [t.work for t in tics]
    print(story)
    expect(story == [(READY, 0), (FIGHT, 0), (FIGHT, 1), (FIGHT, 0), (FIGHT, 1)] and
           any(x == 0 and 0 < y < 1250 for x, y in zip(works[150:], works[151:])), "the goal went " + str(story))
elif HOW == "bots":
    bots = [x for n in range(7) for x in ("-attic", str(5 + n), "addbot")]
    for where, args in [("corridor", [corridor, "-warp", "1", "+assaulttake", "5"])] + [(n, ["-warp", str(n)]) for n in ((12, 13) if episodes else (2, 4))]:
        said, tics = play(args + ["-maxtics", "30000"] + bots)
        ends = [b for a, b in zip(tics, tics[1:] + tics[-1:]) if (a.phase, b.phase) == (FIGHT, CHANGE) or (a.phase, b.phase) == (FIGHT, OVER)]
        took = [t.next for t in ends[:2]]
        print(where, "goals taken in each round", took)
        expect(len(took) == 2 and min(took) >= 1, "bots do not attack in both rounds")
        if where == "corridor":
            start = [b for a, b in zip(tics, tics[1:]) if (a.phase, b.phase) == (READY, FIGHT)][0]
            goal = start.goals[0]
            guards = [m for m in start.men if 288 < m[0] < 800]
            print("guards", guards)
            expect(len(guards) >= 3, "the defenders are not at the goal")
            expect(all(abs(m[0] - goal[0]) + abs(m[1] - goal[1]) < 560 for m in guards), "a guard is far away")
            expect(all(abs(a[0] - b[0]) + abs(a[1] - b[1]) > 60 for i, a in enumerate(guards) for b in guards[:i]), "guards are all in one place")
            # a defender who fell comes back at the place behind the goal that is fought for
            before = set()
            for a, b in zip(tics, tics[1:]):
                down = {m[0] for m in a.arms if m[2] <= 0 and m[1] == (1 if a.round else 2)}
                if a.phase == b.phase == FIGHT and a.next == b.next and any(m[0] in down and m[2] > 0 for m in b.arms):
                    place = b.defend[b.next]
                    expect(any(m[2] > 0 and abs(m[0] - place[0]) <= 160 and abs(m[1] - place[1]) <= 160 for m in b.men), "a defender did not come back at %s" % (place,))
                    before.add(b.next)
            print("defenders came back while these goals were fought for", sorted(before))
            expect(min(before, default=9) < len(start.goals) - 1, "no defender came back before the last goal")
elif HOW == "arms":
    # what somebody has who comes back: nothing, a shotgun that lies there, one at once, or what they had found
    SHOTGUN, FIRST = 1 << 3, 0b101
    bots = [x for n in range(7) for x in ("-attic", str(5 + n), "addbot")]
    for arms in range(4):
        # the corridor has no weapons at all
        where = [corridor, "-warp", "1"] if arms < 3 else ["-warp", "12" if episodes else "2"]
        said, tics = play(where + ["-maxtics", "9000" if arms < 3 else "30000", "+assaultready", "3", "+assaultarms", str(arms)] + bots)
        was, fresh = {}, []
        for t in tics:
            for who, side, health, gun, ammo, owns in t.arms:
                if health > 0 and was.get(who, 0) <= 0:
                    fresh.append((t.phase, owns, ammo))
                was[who] = health
        fresh = fresh[7:]
        sides = {m[1] for t in tics for m in t.arms if m[5] & SHOTGUN and m[2] > 0}
        begins = [b for a, b in zip(tics, tics[1:]) if (a.round, b.round) == (0, 1)]
        print("arms", arms, "came back", len(fresh), "with", sorted({f[1] for f in fresh}), "sides with a shotgun", sides)
        expect(len(fresh) > 5, "nobody came back")
        if arms < 2:
            expect(all(f[1] == FIRST for f in fresh), "they come back with more than the first weapon")
            expect(sides == (set() if arms == 0 else {1, 2}), "the supplies are not right")
        elif arms == 2:
            expect(all(f[1] == FIRST | SHOTGUN for f in fresh), "no shotgun")
        else:
            expect(any(f[1] > FIRST for f in fresh), "nobody kept a weapon")
            expect(begins and all(m[5] == FIRST for m in begins[0].arms if m[2] > 0), "the second round did not begin from nothing")
elif HOW == "drop":
    # the weapon of whoever is fragged lies there for half a minute, with half of its ammunition
    bots = [x for n in range(7) for x in ("-attic", str(5 + n), "addbot")]
    for on in 0, 1:
        said, tics = play([corridor, "-warp", "1", "-maxtics", "6000", "+assaultready", "3", "+assaultarms", "2", "+fragsweaponfalling", str(on)] + bots)
        lie, longest, seen = {}, 0, 0
        for t in tics:
            now = [tuple(x.split()[2:4]) for x in t.things if x.split()[1] == "2001"]
            expect(all(x.split()[5] == "4" for x in t.things if x.split()[1] == "2001"), "not half of the shells")
            seen += sum(at not in lie for at in now)
            lie = {at: lie.get(at, 0) + 1 for at in now}
            longest = max([longest] + list(lie.values()))
        print("weapons left behind", seen, "the longest for", longest)
        expect(seen > 3 and longest <= 1050 if on else not seen, "the weapons are not right")
elif HOW == "regroup":
    shoot = "pad:1:rt:32767 wait:30 pad:1:rt:0 wait:5 "
    said, tics = corridor_with(
        # blue takes the first goal; red backs off through the barrier, blue runs against it and shoots
        GATE + go(1, 14, 75) + "pad:2:ly:32767 wait:14 pad:2:ly:0 " + go(1, 20) + shoot + "wait:130 " + shoot + go(1, 20), *SHORT[:-1], "6")
    hold = [t for t in tics if t.hold]
    after = tics[tics.index(hold[-1]) + 1:]
    red = lambda t: max(t.men[:2], key=lambda m: m[0])
    blue = lambda t: min(t.men[:2], key=lambda m: m[0])
    print("held", len(hold), "tics, blue up to", max(blue(t)[0] for t in hold), "and then", max(blue(t)[0] for t in after),
          "red from", red(hold[0])[0], "to", red(hold[-1])[0], "health", red(hold[-1])[2], min(red(t)[2] for t in after))
    expect(len(hold) == 6 * 35 and len({(t.clock, t.used, t.work) for t in hold}) == 1, "the clock did not wait for 6 seconds")
    expect(780 < max(blue(t)[0] for t in hold) <= 816, "the barrier did not stop blue")
    expect(red(hold[0])[0] < 832 < red(hold[-1])[0], "red did not get through")
    expect(red(hold[-1])[2] == 100, "a shot went through the barrier")
    expect(min(red(t)[2] for t in after) < 100 and max(blue(t)[0] for t in after) > 832, "the barrier is still there")
    expect("Red falls back to goal 2" in said and "Blue attacks goal 2" in said, "no news")
elif HOW == "storeys":
    bots = [x for n in range(7) for x in ("-attic", str(5 + n), "addbot")]
    said, tics = play([corridor, "-warp", "1", "-maxtics", "9000", "+assaultready", "2", "+assaulttake", "3"] + bots)
    first = tics[:next(i for i, t in enumerate(tics) if t.phase == OVER) + 1]
    print(first[-1].goals, changes([(t.round, t.next) for t in first]))
    expect([g[2] for g in first[0].goals] == [120, 0], "the goals are not one above the other")
    expect({(0, 2), (1, 1)} <= {(t.round, t.next) for t in first}, "bots did not take the goals")
    expect(max(m[0] for t in first if t.phase == READY and not t.round for m in t.men if m[0] < 900) < 240, "the gate was open")
    expect("OWNWALL" not in said, "the wall has no picture")
    begun = next(t for a, t in zip(first, first[1:]) if t.work > a.work)
    expect(any(m[0] > 1152 - 192 and m[3] >= 120 for m in begun.men), "the goal in the air was taken from below")
    deep = [sum(256 < m[0] < 512 and m[3] < -100 and m[2] > 0 for m in t.men) for t in first]
    picture = os.path.join(work, "frame.ppm")
    play([corridor, "-warp", "1", "-maxtics", "30", "-framedump", picture, "-frametic", "20"], "drawn.txt")
    expect(os.path.exists(picture), "nothing was drawn")
    print("deep in the water", sum(deep), "of", len(deep))
    expect(sum(deep) < len(deep) / 4, "bots stay at the bottom")
elif HOW == "levels":
    for number in ([11, 12, 13, 15, 17] if episodes else [1, 2, 7, 11, 15]):
        said, tics = play(["-warp", str(number), "-maxtics", "3"])
        goals, starts = tics[-1].goals, tics[-1].defend
        print(number, goals, starts)
        expect(len(goals) == 3, "too few goals")
        for i, a in enumerate(goals):
            expect(all(((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2) ** 0.5 >= 320 for b in goals[:i]), "two goals are next to one another")
        _, again = play(["-warp", str(number), "-maxtics", "3"], "again.txt")
        expect(again[-1] == tics[-1], "other goals the second time")
elif HOW == "dam":
    bots = [x for n in range(7) for x in ("-attic", str(5 + n), "addbot")]
    said, tics = play(["-warp", "911", "-maxtics", "24000", "+assaulttime", "1", "+assaulttake", "8"] + bots)
    over = next((i for i, t in enumerate(tics) if t.phase == OVER), len(tics) - 1)
    print(tics[0].goals, changes([(t.round, t.next) for t in tics[:over + 1]]))
    expect(len(tics[0].goals) == 5, "not its own five goals")
    expect(not re.search(r"\b(DL[A-Z]|SKYDAM)", said), "a picture is missing")
    waiting = [t for t in tics[:over] if t.phase == READY and not t.round and t.clock < 35]
    expect(waiting and all(max(m[0] for m in t.men if m[0] < 5000) < 2750 for t in waiting), "somebody is out of the gate")
    expect(all(max([t.next for t in tics[:over + 1] if t.round == n] + [0]) >= 1 for n in (0, 1)), "bots did not take a goal")
    expect(said.count("DAM") >= 2, "the level does not come again")
else:
    dltest.fail("unknown test " + HOW)
print("PASS: " + HOW)
