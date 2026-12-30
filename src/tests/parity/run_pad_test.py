#!/usr/bin/env python3
"""Game controllers on a split screen, with virtual ones plugged into a real game.

Usage: run_pad_test.py <IWAD> <2.x build dir> <join|solo|maps|setup|extras|eight|deck|dock|quit>

join   two controllers press Start and get players of their own, one walks, one is unplugged
       and plugged in again, then holds Back, leaves, and presses Start to come back
solo   one controller presses A: it drives player 1, and nobody joins
maps   a player who joined is still there, and still driven, on the next map
setup  a player sets their own name, colour and skin from the panel in their view (a tap of Back);
       they stand still meanwhile, and the next run of the game remembers it
extras the controller lights up in its player's colour and shakes when they shoot, until
       rumble is switched off in the panel, which the next run remembers too
eight  eight players on a map with four starts, joining and then all changing map: nobody is
       put on top of anybody else
deck   a Steam Deck's own controls: Start opens the menu for player 1 and nobody joins; after
       letting go of the player (Back held) a push of the stick is enough to have them again
dock   another controller has player 1 before the Deck's controls are touched: it keeps it, and
       the Deck joins with Start like any other
gyro   Gyro aim, switched on in the panel: turning a controller that is held upright turns the player
quit   Quit Game in the menu asks: B says no, A says yes and the game ends
"""

import math
import os
import struct

import dltest

iwad = dltest.arg(1)
build = dltest.arg(2)
scenario = dltest.arg(3)
iwad, build = dltest.need_game(iwad, build)
T = dltest.workdir()

EXTRA = []
FILES = [dltest.legacy_wad(build)]


def skin_wad(path):
    """A PWAD with one skin, the marine's own pictures under another name."""
    lump = b"name = greenguy\nsprite = PLAY\nface = STF\n"
    with open(path, "wb") as w:
        w.write(struct.pack("<4sii", b"PWAD", 1, 12 + len(lump)) + lump +
                struct.pack("<ii8s", 12, len(lump), b"S_SKIN"))
    return path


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
elif scenario == "deck":
    # with the menu open the stick moves nobody
    KEYS = ("wait:20 pad:1:deck wait:10 pad:1:start wait:10 pad:1:ly:-32767 wait:20 pad:1:ly:0 wait:10 "
            "pad:1:start wait:10 pad:1:+back wait:80 pad:1:-back wait:20 pad:1:ly:-32767 wait:30 pad:1:ly:0 wait:20")
elif scenario == "dock":
    KEYS = ("wait:20 pad:1:deck pad:2:on wait:10 pad:2:a wait:10 pad:1:ly:-32767 wait:30 pad:1:ly:0 wait:10 "
            "pad:1:start wait:30")
elif scenario == "quit":
    KEYS = ("wait:20 pad:1:on wait:10 pad:1:a wait:10 pad:1:start wait:5 pad:1:dpup wait:5 "
            "pad:1:a wait:5 pad:1:b wait:5 pad:1:a wait:5 pad:1:a wait:30")
elif scenario == "setup":
    KEYS = ("wait:20 pad:1:on pad:2:on wait:10 pad:2:start wait:30 pad:2:back wait:10 "
            "pad:2:dpright wait:5 pad:2:dpdown wait:5 pad:2:dpright wait:5 "
            "pad:2:dpdown wait:5 pad:2:dpright wait:5 "
            "pad:2:ly:-32767 wait:30 pad:2:ly:0 wait:10 pad:2:back wait:10 "
            "pad:2:ly:-32767 wait:30 pad:2:ly:0 wait:10 quit")
    FILES.append(skin_wad(os.path.join(T, "skin.wad")))
elif scenario == "extras":
    # A: player 1.  Shoot, then Back for the panel, up to Rumble, off, close.
    KEYS = ("wait:20 pad:1:on wait:10 pad:1:a wait:10 pad:1:rt:32767 wait:40 pad:1:rt:-32768 wait:20 "
            "pad:1:back wait:10 " + "pad:1:dpup wait:5 " * 4 + "pad:1:dpright wait:5 pad:1:back wait:10 quit")
elif scenario == "gyro":
    # Walk; turn the controller with gyro aim off, as it is at first, and walk; switch it on in the
    # panel at 125%, turn left for a second, the controller held upright, and walk.
    WALK = "pad:1:ly:-32767 wait:12 pad:1:ly:0 wait:40 "
    TURN = "pad:1:accel:0:0:9800 pad:1:turn:0:0:785 wait:35 pad:1:turn:0:0:0 wait:5 "
    KEYS = ("wait:20 pad:1:motion wait:10 pad:1:a wait:10 " + WALK + TURN + WALK + "pad:1:back wait:10 " +
            "pad:1:dpup wait:5 pad:1:dpup wait:5 pad:1:dpright wait:5 pad:1:dpup wait:5 pad:1:dpright wait:5 "
            "pad:1:back wait:10 " + TURN + WALK + "quit")
elif scenario == "eight":
    KEYS = ("wait:20 " + " ".join("pad:%d:on" % n for n in range(1, 9)) + " wait:10 " +
            "".join("pad:%d:start wait:12 " % n for n in range(2, 9)) +
            "wait:60 " + "pad:2:a wait:20 " * 10 + "quit")
    EXTRA = ["-attic", "200", "exitlevel"]
else:
    dltest.fail("unknown scenario " + scenario)

os.makedirs(os.path.join(T, "home"), exist_ok=True)
dump = os.path.join(T, "state.txt")
code = dltest.run([dltest.exe(build), "-headless", "-nosound", "-iwad", iwad, "-file"] + FILES + [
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
elif scenario == "deck":
    expect("Controller is player 1.", 2)
    expect("Controller left player 1.")
    if max(counts) != 1:
        dltest.fail("Start on a Steam Deck made %d players" % max(counts))
    moving = [tics[i] for i in range(1, len(players)) if players[i] and players[i - 1] and players[i] != players[i - 1]]
    bouts = sum(1 for k, t in enumerate(moving) if k == 0 or t - moving[k - 1] > 20)
    if bouts != 1:
        dltest.fail("player 1 moved in %d bouts, not 1 (tics %s)" % (bouts, moving))
    if walked(players[0], players[-1]) < 100:
        dltest.fail("the stick did not move player 1")
elif scenario == "dock":
    expect("Controller is player 1.")
    expect("Controller is player 2.")
    joined = counts.index(2)
    if players[joined - 1] != players[0] or counts[-1] != 2:
        dltest.fail("the Deck's stick moved the other controller's player")
elif scenario == "quit":
    asked = [x.split(" -> ", 1)[1] for x in said.splitlines() if x.startswith("KEY pad:1:") and " -> " in x]
    if tics[-1] > 200:
        dltest.fail("A did not quit the game: %s" % asked)
    if sum(x.startswith("message: ") for x in asked) < 2 or not asked[-1].startswith("message: "):
        dltest.fail("B did not say no: %s" % asked)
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
elif scenario == "setup":
    expect("Controller is player 2.")
    # pushed twice, but only the push after the panel closed moves anybody
    moving = [tics[i] for i in range(1, len(players))
              if len(players[i]) == 2 and len(players[i - 1]) == 2 and players[i] != players[i - 1]]
    bouts = sum(1 for k, t in enumerate(moving) if k == 0 or t - moving[k - 1] > 20)
    if bouts != 1:
        dltest.fail("players moved in %d bouts, not 1 (tics %s)" % (bouts, moving))
    saved = ""
    for root, _, files in os.walk(os.path.join(T, "home")):
        for name in files:
            saved += dltest.read(os.path.join(root, name))
    for line in ('player 1 name "Sarge"', "player 1 color 2", 'player 1 skin "greenguy"'):
        if line not in saved:
            dltest.fail("not saved: %s\n%s" % (line, saved[-3000:]))

    # the next run of the game knows them
    again = os.path.join(T, "again")
    os.mkdir(again)
    code = dltest.run([dltest.exe(build), "-headless", "-nosound", "-iwad", iwad, "-file"] + FILES + [
                       "-warp", "1", "1", "-maxtics", "200", "-keys",
                       "wait:20 pad:1:on wait:10 pad:1:start wait:20 quit"],
                      cwd=again, log=os.path.join(again, "run.log"), limit=150,
                      env=dltest.environment(os.path.join(T, "home")))
    said = dltest.read(os.path.join(again, "run.log"), os.path.join(again, "stdout.txt"))
    if code != 0:
        dltest.fail("the game exited with %d the second time\n%s" % (code, said[-3000:]))
    expect("Sarge joined the game.")
    if "No skin called" in said:
        dltest.fail("the saved skin was not found\n" + said[-3000:])
elif scenario == "extras":
    if "pad 1 light 0 255 0" not in said:
        dltest.fail("the controller did not turn green\n" + said[-3000:])
    if "pad 1 rumbles" not in said:
        dltest.fail("shooting did not shake the controller\n" + said[-3000:])

    again = os.path.join(T, "again")
    os.mkdir(again)
    code = dltest.run([dltest.exe(build), "-headless", "-nosound", "-iwad", iwad, "-file"] + FILES + [
                       "-warp", "1", "1", "-maxtics", "200", "-keys",
                       "wait:20 pad:1:on wait:10 pad:1:a wait:10 pad:1:rt:32767 wait:40 quit"],
                      cwd=again, log=os.path.join(again, "run.log"), limit=150,
                      env=dltest.environment(os.path.join(T, "home")))
    said = dltest.read(os.path.join(again, "run.log"), os.path.join(again, "stdout.txt"))
    if code != 0 or "pad 1 light" not in said:
        dltest.fail("the second run failed (%d)\n%s" % (code, said[-3000:]))
    if "pad 1 rumbles" in said:
        dltest.fail("rumble was switched off and it still shook\n" + said[-3000:])
elif scenario == "gyro":
    # which way they walked before and after
    way = []
    for i in range(1, len(players)):
        (a, b), (x, y) = players[i - 1][0], players[i][0]
        if (a, b) != (x, y):
            if not way or i - way[-1][2] > 20:
                way.append([a, b, i, 0, 0])
            way[-1][2:] = [i, x - way[-1][0], y - way[-1][1]]
    if len(way) != 3:
        dltest.fail("the player walked %d times, not 3" % len(way))
    ahead = [math.degrees(math.atan2(w[4], w[3])) for w in way]
    off, on = (ahead[1] - ahead[0] + 180) % 360 - 180, (ahead[2] - ahead[1]) % 360
    print("turned %.1f degrees with gyro aim off, %.1f with it on" % (off, on))
    if abs(off) > 1:
        dltest.fail("gyro aim is on without being asked for")
    if not 50 <= on <= 80:
        dltest.fail("turning the controller left by about 50 degrees at 125%% turned the player by %.1f" % on)
    config = dltest.read(os.path.join(T, "home", "legacy", "config.cfg"))
    if "player 0 gyro 1" not in config or "player 0 gyrospeed 125" not in config:
        dltest.fail("the gyro settings are not saved")
elif scenario == "eight":
    if "telefrag" in said:
        dltest.fail("\n".join(x for x in said.splitlines() if "telefrag" in x))
    if "Loading map E1M2" not in said:
        dltest.fail("the game did not get to the next map")
    # both maps are left at tic 200: everybody is there before, and again after
    new = next(i for i in range(1, len(tics)) if tics[i] < tics[i - 1])
    last = max(i for i in range(len(counts)) if counts[i])
    first = max(i for i in range(new) if counts[i])
    for what, i in (("first", first), ("next", last)):
        apart = players[i]
        if len(apart) != 8:
            dltest.fail("%d players on the %s map" % (len(apart), what))
        for k, (x, y) in enumerate(apart):
            for a, b in apart[k + 1:]:
                if abs(x - a) < 32 and abs(y - b) < 32:
                    dltest.fail("two players on top of each other on the %s map: %s" % (what, apart))
else:
    expect("Controller is player 1.")
    if max(counts) != 1:
        dltest.fail("somebody joined")
    if walked([start], players[-1]) < 100:
        dltest.fail("the stick did not move player 1: %s to %s" % (start, players[-1][0]))
print("PASS")
