#!/usr/bin/env python3
"""A controller works the map while it is open, and the player again when it is closed.

Usage: run_pad_map.py <IWAD> <2.x build dir> <single|split>

single  zoom, move, back to the player, mark; the player meanwhile walks but
        does not turn
split   two players each work a map of their own
OpenGL is left out where it cannot draw without a screen.
"""
import math
import os
import re

import dltest

iwad, build = dltest.need_game(dltest.arg(1), dltest.arg(2))
scenario = dltest.arg(3)
T = dltest.workdir()

LOOK = "look "
if scenario == "single":
    WALK = "pad:1:ly:-32767 wait:12 pad:1:ly:0 wait:30 "
    KEYS = ("wait:20 pad:1:on wait:5 pad:1:a wait:10 " + WALK +
            "pad:1:y wait:5 " + LOOK +                                                      # 0 open
            "pad:1:+rightshoulder wait:20 pad:1:-rightshoulder wait:5 " + LOOK +            # 1 nearer
            "pad:1:rx:32767 wait:15 pad:1:rx:0 wait:5 " + LOOK +                            # 2 moved right
            "pad:1:ry:-32767 wait:15 pad:1:ry:0 wait:5 " + LOOK +                           # 3 moved up
            "pad:1:x wait:5 " + WALK + LOOK +                                               # 4 stays there
            "pad:1:rightstick wait:5 " + LOOK +                                             # 5 back to the player
            "pad:1:+leftshoulder wait:120 pad:1:-leftshoulder wait:5 " + LOOK +             # 6 as far out as it goes
            "pad:1:y wait:5 " + LOOK +                                                      # 7 closed
            "pad:1:rx:32767 wait:10 pad:1:rx:0 wait:5 " + WALK +
            "pad:1:y wait:5 " + LOOK + "quit")                                              # 8 open again
elif scenario == "split":
    KEYS = ("wait:20 pad:1:on pad:2:on wait:5 pad:1:a wait:5 pad:2:start wait:20 pad:1:y pad:2:y wait:5 " + LOOK +
            "pad:2:+rightshoulder wait:20 pad:2:-rightshoulder pad:2:rx:32767 wait:15 pad:2:rx:0 wait:5 " + LOOK +
            "pad:2:rightstick wait:5 " + LOOK + "pad:2:y wait:5 " + LOOK + "quit")
else:
    dltest.fail("unknown scenario " + scenario)


def walks():
    """Which way the player walked: before, with the map open, and after turning with it closed.
    Only a run without a screen writes down where everybody is."""
    dump = os.path.join(T, "state.txt")
    code = dltest.run([dltest.exe(build), "-headless", "-nosound", "-nomonsters", "-iwad", iwad, "-file",
                       dltest.legacy_wad(build), "-warp", "1", "1", "-maxtics", "1500", "-statedump", dump,
                       "-keys", KEYS], cwd=T, log=os.path.join(T, "run.log"), limit=100,
                      env=dltest.environment(home=T, SteamDeck=0))
    if code != 0:
        dltest.fail("the run without a screen exited with %d" % code)
    at = []
    with open(dump) as f:
        for line in f:
            word = line.split()
            if word[0] == "M" and word[1] == "1":
                at.append((float(word[2]), float(word[3])))
    way = []
    for i in range(1, len(at)):
        if at[i] != at[i - 1]:
            if not way or i - way[-1][2] > 15:
                way.append([at[i - 1][0], at[i - 1][1], i, 0, 0])
            way[-1][2:] = [i, at[i][0] - way[-1][0], at[i][1] - way[-1][1]]
    if len(way) != 3:
        dltest.fail("the player walked %d times, not 3" % len(way))
    ahead = [math.degrees(math.atan2(w[4], w[3])) for w in way]
    turned = [abs((b - a + 180) % 360 - 180) for a, b in zip(ahead, ahead[1:])]
    print("turned %.1f degrees with the map open, %.1f with it closed" % tuple(turned))
    if turned[0] > 1:
        dltest.fail("the stick turns the player while it moves the map")
    if turned[1] < 10:
        dltest.fail("the stick does not turn the player when the map is closed")


def play(renderer):
    work = os.path.join(T, renderer)
    os.mkdir(work)
    env = dltest.environment(home=work, SteamDeck=0)
    env["SDL_VIDEODRIVER"] = "offscreen"
    log = os.path.join(work, "run.log")
    code = dltest.run([dltest.exe(build), "-" + renderer, "-nosound", "-nomonsters", "-iwad", iwad,
                       "-file", dltest.legacy_wad(build), "-warp", "1", "1", "-keys", KEYS, "-framedump", os.path.join(work, "x.ppm"),
                       "-frametic", "20000", "-width", "640", "-height", "400"], cwd=work, log=log, limit=100, env=env)
    said = dltest.read(*[f for f in (log, os.path.join(work, "stdout.txt")) if os.path.exists(f)])
    if renderer == "opengl" and "GL init: no errors" not in said:
        return
    if code != 0:
        dltest.fail("the game exited with %d\n%s" % (code, said[-3000:]))

    looks = [line for line in said.splitlines() if line.startswith("KEY look")]
    maps = [{int(k): (float(x), float(y), float(w), bool(f)) for k, x, y, w, f in
             re.findall(r" map (\d) at (-?\d+) (-?\d+), (\d+) wide(, following)?", line)} for line in looks]

    def expect(what, ok):
        if not ok:
            dltest.fail("%s: %s\n%s" % (renderer, what, "\n".join(looks)))

    if scenario == "split":
        expect("four looks", len(maps) == 4)
        expect("both maps open", sorted(maps[0]) == [0, 1])
        one, two = maps[0][0], maps[0][1]
        expect("player 1's map is left alone", maps[1][0] == one and maps[2][0] == one)
        expect("player 2's map is nearer", maps[1][1][2] < 0.7 * two[2])
        expect("and moved right", maps[1][1][0] > two[0] + 0.1 * maps[1][1][2] and not maps[1][1][3])
        expect("and goes back to them", maps[2][1][3] and abs(maps[2][1][0] - two[0]) < 9)
        expect("player 2's map is closed", sorted(maps[3]) == [0])
        print("ok:", renderer)
        return

    expect("nine looks", len(maps) == 9)
    expect("the map is open", maps[0].get(0) and maps[0][0][3])
    m = [i.get(0) for i in maps]
    expect("RB zooms in", m[1][2] < 0.7 * m[0][2] and m[1][3])
    expect("the stick moves it right", m[2][0] > m[1][0] + 0.1 * m[1][2] and abs(m[2][1] - m[1][1]) < 2 and not m[2][3])
    expect("and up", m[3][1] > m[2][1] + 0.1 * m[1][2] and abs(m[3][0] - m[2][0]) < 2)
    expect("it stays there while the player walks", m[4] == m[3])
    expect("X marks it", said.lower().count("bookmark. 0") == 1)
    expect("R3 goes back to the player", m[5][3] and math.hypot(m[5][0] - m[1][0], m[5][1] - m[1][1]) > 20)
    expect("LB zooms out", m[6][2] > m[0][2] * 1.2)
    expect("Y closes it", m[7] is None)
    expect("Y opens it on the player", m[8] and m[8][3])
    print("ok:", renderer)


for r in ("software", "opengl"):
    play(r)
if scenario == "single":
    walks()
