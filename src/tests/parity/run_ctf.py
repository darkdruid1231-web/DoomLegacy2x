#!/usr/bin/env python3
"""Capture the flag between two players on one screen, in one small room (mk_ctf_wad.py).
Controllers walk them in a straight line between the flags; the state dump says where the flags are.

rules  a flag is taken, brought home and counted; not while the own flag is away; whoever dies
       drops it; its own side returns it by touching it, or else it goes home by itself.
drop   the carrier puts the flag down with a button, and cannot take it again for two seconds.
bots   bots take the flags, bring them home and return them.
own    they do it on the levels of legacy.wad too, and those follow one another.
limit  the level ends when a side has brought home enough, and the next one starts from nothing.
save   a game saved while a flag is carried goes on from there.

Usage: run_ctf.py <IWAD> <dir with doomlegacy and legacy.wad> <rules|drop|limit|save|bots|own>
"""
import os

import dltest

iwad, build = dltest.need_game(dltest.arg(1), dltest.arg(2))
HOW = dltest.arg(3)
work = dltest.workdir()
levels = "E1M1,E1M2" if b"E1M1\0" in open(iwad, "rb").read() else "MAP01,MAP02"
room = os.path.join(work, "room.wad")
if dltest.run(dltest.script("mk_ctf_wad.py", room, levels, "3" if HOW == "bots" else "1")) != 0:
    dltest.fail("no map with flags")

HOME, CARRIED, DROPPED = 0, 1, 2
BLUE, RED = 1, 2
JOIN = "wait:20 pad:1:on wait:5 pad:1:a wait:3 pad:2:on wait:5 pad:2:start wait:20 do:side=blue wait:10 "


def go(player, tics, back=False):
    return "pad:%d:ly:%d wait:%d pad:%d:ly:0 wait:12 " % (player, 32767 if back else -32768, tics, player)


def play(keys, *args):
    """Returns what the game said and, for every tic, the flags as {side: (state, carrier, tics, x, y, score)}."""
    dump, home = os.path.join(work, "dump.txt"), os.path.join(work, "home")
    os.makedirs(home, exist_ok=True)
    code = dltest.run([dltest.exe(build), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(build), room,
                       "-warp", "1", "-nomonsters", "+deathmatch", "1", "+teamplay", "Sides", "+ctf", "1",
                       "-statedump", dump, "-maxtics", "8000", "-keys", JOIN + keys + " quit"] + list(args),
                      cwd=work, log=os.path.join(work, "log.txt"), limit=100, env=dltest.environment(home))
    said = dltest.read(os.path.join(work, "stdout.txt"), os.path.join(work, "log.txt"))
    if code != 0:
        print(said[-3000:])
        dltest.fail("the game ended with %d" % code)
    flags = []
    for block in dltest.blocks(dump):
        found = [line.split()[2:] for line in block.splitlines() if line.startswith("M flag ")]
        flags.append({int(f[0]): tuple(int(v) for v in f[1:]) for f in found})
    return said, flags


def expect(said, *events):
    """The messages about flags, in this order, and nothing else."""
    words = (" took the ", " dropped the ", " put down the ", " returned the ", " brought the ", " is back")
    got = [line.strip() for line in said.splitlines() if any(w in line for w in words) and "flag" in line]
    # player 1 is called what the user of the computer is called
    for i, line in enumerate(got):
        who = next((line.split(w)[0] for w in words[:5] if w in line), "Ranger")
        if who != "Ranger":
            got[i] = "Doomguy" + line[len(who):]
    if got != list(events):
        dltest.fail("expected\n  %s\ngot\n  %s" % ("\n  ".join(events), "\n  ".join(got)))


if HOW == "rules":
    said, flags = play(
        # blue scores
        go(1, 150) + go(1, 150, True)
        # both take a flag, so blue cannot score
        + go(1, 150) + go(2, 150) + go(1, 150, True)
        # red falls beside blue, who thereby returns its own flag, and then scores
        + "do:kill=2 wait:20 " + go(1, 60)
        # blue falls in the red base, and nobody touches the flag
        + go(1, 150) + "do:kill=1 wait:100 ", "+flagreturn", "2")
    expect(said, "Doomguy took the red flag", "Doomguy brought the red flag home",
           "Doomguy took the red flag", "Ranger took the blue flag", "Ranger dropped the blue flag",
           "Doomguy returned the blue flag", "Doomguy brought the red flag home",
           "Doomguy took the red flag", "Doomguy dropped the red flag", "The red flag is back")
    scores = [(f[BLUE][5], f[RED][5]) for f in flags]
    if [x for i, x in enumerate(scores) if not i or x != scores[i - 1]] != [(0, 0), (1, 0), (2, 0)]:
        dltest.fail("the score went " + str(sorted(set(scores))))
    floor = [f[RED] for f in flags if f[RED][0] == DROPPED]
    if len(floor) not in (69, 70) or min(x[3] for x in floor) < 960 << 16:
        dltest.fail("the flag did not lie for two seconds where blue fell")
    if flags[-1][RED][:3] != flags[0][RED][:3] or flags[-1][RED][3:5] != flags[0][RED][3:5]:
        dltest.fail("the flag is not back in its place")
elif HOW == "drop":
    # at the far wall, where it stays within reach; holding the button since before does not count
    said, flags = play("pad:1:+x " + go(1, 150) + "pad:1:-x wait:9 pad:1:+x wait:9 pad:1:-x wait:100 ")
    expect(said, "Doomguy took the red flag", "Doomguy put down the red flag", "Doomguy took the red flag")
    floor = [f[RED] for f in flags if f[RED][0] == DROPPED]
    if len(floor) not in (70, 71, 72):
        dltest.fail("it lay on the floor for %d tics" % len(floor))
elif HOW in ("bots", "own"):
    home = os.path.join(work, "home")
    os.makedirs(home, exist_ok=True)
    first, files, more = ("1", [room], ["+capturelimit", "0", "-maxtics", "7000"]) if HOW == "bots" else (
        "901", [], ["+capturelimit", "2", "+intermissiontime", "2", "-maxtics", "20000"])
    bots = [x for n in range(5) for x in ("-attic", str(5 + n), "addbot")]
    # without keys to press it runs as fast as it can
    code = dltest.run([dltest.exe(build), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(build)] + files +
                      ["-warp", first, "-nomonsters", "+deathmatch", "1", "+teamplay", "Sides", "+ctf", "1"] + more + bots, cwd=work, log=os.path.join(work, "log.txt"), limit=100, env=dltest.environment(home))
    said = dltest.read(os.path.join(work, "stdout.txt"), os.path.join(work, "log.txt"))
    counts = [said.count(s) for s in (" brought the ", " returned the ", " took the blue flag", " took the red flag")]
    if code != 0 or min(counts) < 2:
        dltest.fail("code %d; brought home, returned, took blue, took red: %s" % (code, counts))
    print(counts)
    loaded = [line.split("Loading map ")[1].split()[0] for line in said.splitlines() if "Loading map " in line]
    if HOW == "own" and [x.rstrip(".") for x in loaded[:4]] != ["CTF1", "CTF2", "CTF3", "CTF1"]:
        dltest.fail("the levels are " + str(loaded))
elif HOW == "limit":
    said, flags = play((go(1, 150) + go(1, 150, True)) * 2 + "wait:600 ", "+capturelimit", "2", "+intermissiontime", "2")
    scores = [f[BLUE][5] for f in flags]
    if not 1 <= scores.count(2) <= 3:
        dltest.fail("the level did not end with the second flag")
    if said.count("Loading map") != 2 or scores[-1] != 0 or flags[-1][RED][0] != HOME:
        dltest.fail("the next level does not start from nothing")
elif HOW == "save":
    said, flags = play(go(1, 150) + "do:save=0=FLAG wait:30 " + go(1, 150, True) + "do:load=0 wait:60 " + go(1, 150, True))
    expect(said, "Doomguy took the red flag", "Doomguy brought the red flag home", "Doomguy brought the red flag home")
    story = [(f[RED][0], f[BLUE][5]) for f in flags]
    story = [x for i, x in enumerate(story) if not i or x != story[i - 1]]
    if story != [(HOME, 0), (CARRIED, 0), (HOME, 1), (CARRIED, 0), (HOME, 1)]:
        dltest.fail("the flag and the score went " + str(story))
else:
    dltest.fail("unknown test " + HOW)
print("PASS: " + HOW)
