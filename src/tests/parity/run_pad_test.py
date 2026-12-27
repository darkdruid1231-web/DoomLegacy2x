#!/usr/bin/env python3
"""Game controllers on a split screen, with virtual ones plugged into a real game.

Usage: run_pad_test.py <IWAD> <2.x build dir> <join|solo|maps>

join   two controllers press Start and get players of their own, one walks, one is unplugged
       and plugged in again, then holds Back, leaves, and presses Start to come back
solo   one controller presses A: it drives player 1, and nobody joins
maps   a player who joined is still there, and still driven, on the next map
"""

import os

import dltest

iwad = dltest.arg(1)
build = dltest.arg(2)
scenario = dltest.arg(3)
iwad, build = dltest.need_game(iwad, build)
T = dltest.workdir()

EXTRA = []
if scenario == "join":
    KEYS = ("wait:20 pad:1:on pad:2:on wait:10 pad:1:start wait:10 pad:2:start wait:30 "
            "pad:1:ly:-32767 wait:30 pad:1:ly:0 wait:10 "
            "pad:2:off wait:20 pad:2:on wait:20 pad:2:+back wait:80 pad:2:-back wait:30 pad:2:start wait:40")
elif scenario == "maps":
    # the level ends at tic 100; A moves the tally along
    KEYS = ("wait:20 pad:1:on wait:10 pad:1:start wait:100 " +
            # the stick is held right through, so that it walks as soon as the new map starts
            "pad:1:ly:-32767 " + "pad:1:a wait:20 " * 8 + "quit")
    EXTRA = ["-attic", "100", "exitlevel"]
elif scenario == "solo":
    KEYS = "wait:20 pad:1:on wait:10 pad:1:a wait:10 pad:1:ly:-32767 wait:30 pad:1:ly:0 wait:20"
else:
    dltest.fail("unknown scenario " + scenario)

dump = os.path.join(T, "state.txt")
code = dltest.run([dltest.exe(build), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(build),
                   "-warp", "1", "1", "-maxtics", "400", "-statedump", dump, "-keys", KEYS] + EXTRA,
                  cwd=T, log=os.path.join(T, "run.log"), limit=150,
                  env=dltest.environment(os.path.join(T, "home")))
said = dltest.read(os.path.join(T, "run.log"), os.path.join(T, "stdout.txt"))
if code != 0:
    dltest.fail("the game exited with %d\n%s" % (code, said[-3000:]))

# the player pawns (thing type 1) of every tic
players = []
tics = []
with open(dump) as f:
    for line in f:
        word = line.split()
        if word[0] == "T":
            players.append([])
            tics.append(int(word[1]))
        elif word[0] == "M" and word[1] == "1":
            players[-1].append((float(word[2]), float(word[3])))


def expect(text, times=1):
    n = said.count(text)
    if n != times:
        dltest.fail("'%s' was said %d times, not %d\n%s" % (text, n, times, said[-3000:]))


def walked(before, after):
    """How far the one who went farthest is from where anybody was.  Which way "forward" is
    depends on the map, so only distance counts."""
    return max(min(((x - a) ** 2 + (y - b) ** 2) ** 0.5 for a, b in before) for x, y in after)


counts = [len(p) for p in players]
start = players[0][0]
if scenario == "join":
    expect("Controller is player 2.")
    expect("Controller is player 3.", 2)
    expect("Controller of player 3 unplugged.")
    expect("Controller of player 3 is back.")
    expect("Controller left player 3.")
    gone = len(counts) - counts[::-1].index(2) - 1  # the last tic with only two
    if max(counts) != 3 or counts[-1] != 3 or gone < counts.index(3):
        dltest.fail("players on the map: at most %d, %d at the end" % (max(counts), counts[-1]))
    if start not in players[-1]:
        dltest.fail("player 1, with no controller, moved")
    moved = walked(players[counts.index(3)], players[gone])
    if moved < 100:
        dltest.fail("player 2's stick moved them %d units" % moved)
elif scenario == "maps":
    expect("Controller is player 2.")
    if "Loading map E1M2" not in said:
        dltest.fail("the game did not get to the next map")
    # the second level starts where the tic count goes back.  It is exited at tic 100 too, so
    # look at the last tic with anybody on it.
    new = next(i for i in range(1, len(tics)) if tics[i] < tics[i - 1])
    last = max(i for i in range(len(counts)) if counts[i])
    if last <= new or counts[last] != 2:
        dltest.fail("%d players on the next map" % (counts[last] if last > new else 0))
    before, after = players[new + 2], players[last]
    if walked(before, after) < 100:
        dltest.fail("the stick moved nobody on the next map: %s to %s" % (before, after))
else:
    expect("Controller is player 1.")
    if max(counts) != 1:
        dltest.fail("somebody joined")
    if walked([start], players[-1]) < 100:
        dltest.fail("the stick did not move player 1: %s to %s" % (start, players[-1][0]))
print("PASS")
