#!/usr/bin/env python3
"""Domination between two players on one screen, in one small room with three posts (mk_ctf_wad.py).

rules   a post is taken by standing in its ring, not while the other side is there too; it scores for
        who has it, and frags do not.
limit   the level ends when a side has enough, and the next one starts from nothing.
bots    bots go for the posts, in the room and on our own levels: both sides take some and score.
save    a game saved while a post is being taken goes on from there.
exit    the exits are shut: only the score or the clock ends the level.
levels  on a level that marks no posts the game finds places: the same ones each time, and not close together.
        Our own levels mark theirs, the same for both sides however many are asked for.

Usage: run_domination.py <IWAD> <dir with doomlegacy and legacy.wad> <rules|limit|save|levels|bots|exit>
"""
import os

import dltest

iwad, build = dltest.need_game(dltest.arg(1), dltest.arg(2))
HOW = dltest.arg(3)
work = dltest.workdir()
episodes = b"E1M1\0" in open(iwad, "rb").read()
room = os.path.join(work, "room.wad")
if dltest.run(dltest.script("mk_ctf_wad.py", room, "E1M1,E1M2" if episodes else "MAP01,MAP02", "1", "posts")) != 0:
    dltest.fail("no map with posts")

NOBODY, BLUE, RED = 0, 1, 2
JOIN = "wait:20 pad:1:on wait:5 pad:1:a wait:3 pad:2:on wait:5 pad:2:start wait:20 do:side=blue wait:10 "


def go(player, tics, rest=0):
    return "pad:%d:ly:-32768 wait:%d pad:%d:ly:0 wait:%d " % (player, tics, player, 12 + rest)


def play(args, name="dump.txt"):
    """Returns what the game said and, for every tic, the posts: [(letter, owner, taker, work, x, y, z, blue, red)]."""
    dump, home = os.path.join(work, name), os.path.join(work, "home")
    os.makedirs(home, exist_ok=True)
    code = dltest.run([dltest.exe(build), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(build)] + args +
                      ["-nomonsters", "+deathmatch", "1", "+teamplay", "Sides", "+domination", "1", "-statedump", dump],
                      cwd=work, log=os.path.join(work, "log.txt"), limit=100, env=dltest.environment(home))
    said = dltest.read(os.path.join(work, "stdout.txt"), os.path.join(work, "log.txt"))
    if code != 0:
        print(said[-3000:])
        dltest.fail("the game ended with %d" % code)
    tics = []
    for block in dltest.blocks(dump):
        found = [line.split()[2:] for line in block.splitlines() if line.startswith("M post ")]
        tics.append([(f[0],) + tuple(int(v) for v in f[1:]) for f in found])
    return said, tics


def room_with(keys, *args):
    return play([room, "-warp", "1", "-maxtics", "8000", "-keys", JOIN + keys + " quit"] + list(args))


def changes(values):
    return [x for i, x in enumerate(values) if not i or x != values[i - 1]]


if HOW == "rules":
    said, tics = room_with(
        # blue takes A and goes on to B, where red has come too
        go(1, 7, 90) + go(2, 22) + go(1, 11, 120)
        # red falls, and that is what blue has waited for
        + "do:kill=2 wait:400 ")
    if [(p[0], p[4], p[5]) for p in tics[-1]] != [("A", 256, 256), ("B", 512, 256), ("C", 768, 256)]:
        dltest.fail("the posts are not where the level has them: " + str(tics[-1]))
    a, b = changes([t[0][1] for t in tics]), changes([t[1][1:3] for t in tics])
    print(a, b, tics[-1][0][7:])
    if a != [NOBODY, BLUE] or b[-1] != (BLUE, NOBODY) or any(t[2][1] for t in tics):
        dltest.fail("the posts did not go to who stood there")
    # 70 tics alone; with both there it stands still
    alone = [t[0][3] for t in tics if t[0][2] == BLUE]
    if alone != list(range(2, 140, 2)):
        dltest.fail("taking A went " + str(alone))
    still = max(sum(1 for t in tics if t[1][3] == n) for n in set(t[1][3] for t in tics) if n)
    if still < 60:
        dltest.fail("B went on changing hands with both sides there")
    # a point for every 5 seconds of a post, and none for the frag
    held = sum(sum(1 for t in tics if t[i][1] == BLUE) // 175 for i in range(3))
    if tics[-1][0][7:] != (held, 0) or held < 4:
        dltest.fail("the score is %s and not %d to 0" % (tics[-1][0][7:], held))
    for line in "took post A", "took post B":
        if said.count(line) != 1:
            dltest.fail("no news: " + line)
elif HOW == "limit":
    said, tics = room_with(go(1, 7, 1100), "+domscore", "2", "+domtake", "0", "+intermissiontime", "2")
    scores = changes([t[0][7] for t in tics])
    if said.count("Loading map") != 2 or scores[:4] != [0, 1, 2, 0] or tics[-1][0][1] != NOBODY:
        dltest.fail("the level did not end with the second point: " + str(scores))
elif HOW == "exit":
    # somebody leaves by an exit every 50 tics
    said, tics = play([room, "-warp", "1", "-maxtics", "400", "-hubtravel", "50"])
    if said.count("Loading map") != 1 or len(tics) < 390:
        dltest.fail("an exit ended the level")
    said, tics = play([room, "-warp", "1", "-maxtics", "3000", "+timelimit", "1", "+intermissiontime", "2"])
    if said.count("Loading map") != 2:
        dltest.fail("the clock did not end the level")
elif HOW == "save":
    said, tics = room_with(go(1, 7) + "do:save=0=POST wait:120 do:load=0 wait:200 ")
    got = changes([t[0][1] for t in tics])
    works = [t[0][3] for t in tics]
    if got != [NOBODY, BLUE, NOBODY, BLUE] or not any(x == 0 and 0 < y < 138 for x, y in zip(works[100:], works[101:])):
        dltest.fail("the post went %s, the work %s" % (got, changes(works)))
elif HOW == "levels":
    for number in ([11, 12, 13, 901, 902] if episodes else [1, 7, 16, 901, 902]):
        _, tics = play(["-warp", str(number), "-maxtics", "3", "+domposts", "4" if number == 902 else "3"])
        spots = [p[4:7] for p in tics[-1]]
        print(number, spots)
        if len(spots) != (4 if number == 902 else 3) or "".join(p[0] for p in tics[-1]) != "ABCD"[:len(spots)]:
            dltest.fail("too few posts")
        for i, a in enumerate(spots):
            for b in spots[:i]:
                if abs(a[0] - b[0]) + abs(a[1] - b[1]) < 350:
                    dltest.fail("two posts are next to one another")
        _, again = play(["-warp", str(number), "-maxtics", "3", "+domposts", "4" if number == 902 else "3"], "again.txt")
        if again[-1] != tics[-1]:
            dltest.fail("other posts the second time")
    for number in (901, 902, 903):
        for want in (2, 3, 4, 5):
            _, tics = play(["-warp", str(number), "-maxtics", "3", "+domposts", str(want)])
            spots = [p[4:6] for p in tics[-1]]
            print(number, want, spots)
            if len(spots) != want or sorted(spots) != sorted((-x, -y) for x, y in spots):
                dltest.fail("the posts are not the same for both sides")
elif HOW == "bots":
    # one more for the side of the player, who just stands there
    bots = [x for n in range(6) for x in ("-attic", str(5 + n), "addbot")]
    for where, args in (("room", [room, "-warp", "1"]), ("901", ["-warp", "901"]), ("902", ["-warp", "902"]), ("903", ["-warp", "903"])):
        said, tics = play(args + ["-maxtics", "6000", "+domscore", "0"] + bots)
        score = tics[-1][0][7:]
        # how often each post went to a side
        took = [sum(1 for x in changes([t[i][1] for t in tics]) if x != NOBODY) for i in range(len(tics[-1]))]
        held = [sum(1 for t in tics for p in t if p[1] == side) for side in (BLUE, RED)]
        print(where, "score", score, "taken", took, "held", held)
        if min(score) < 10 or min(took) < 1 or sum(took) < 6:
            dltest.fail("the bots do not fight for the posts")
else:
    dltest.fail("unknown test " + HOW)
print("PASS: " + HOW)
