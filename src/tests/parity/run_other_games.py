#!/usr/bin/env python3
"""Pictures of Chex Quest, Heretic and Hexen that have been wrong before.

Usage: run_other_games.py <iwad> <2x dir> <floor|ending|door|bar|start>

floor   chex.wad     OpenGL: the blue floor where E1M1 starts has no holes that show the sky
ending  chex.wad     the warrior moves at the end of a level, alone and in co-op, and nothing is written on
                     its picture as if that were a map
door    hexen.wad    OpenGL: the double door of MAP01 is there, and opens
bar     heretic.wad  OpenGL: health and ammunition stay on the status bar while the map is open
start   chex3.wad    OpenGL: Chex Quest 3 starts, and E2M2 has a night sky, not the pattern of its sky marker
"""
import glob
import os

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2), "skipped: no such IWAD, or no binary")
CASE = dltest.arg(3)
T = dltest.workdir()
W, H = 640, 400
PAD = "wait:20 pad:1:on wait:5 pad:1:a wait:5 "


def play(name, renderer, keys, tic, level=("1", "1")):
    """Returns the folder it ran in; frame.ppm is the picture of the level at that tic."""
    work = os.path.join(T, name)
    os.mkdir(work)
    env = dltest.environment(work, SteamDeck=0)
    env["SDL_VIDEODRIVER"] = "offscreen"
    dltest.run([dltest.exe(d2), "-" + renderer, "-nosound", "-nomonsters", "-width", str(W), "-height", str(H),
                "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-warp", *level, "-framedump",
                os.path.join(work, "frame.ppm"), "-frametic", str(tic), "-keys", keys],
               cwd=work, log=os.path.join(work, "run.log"), limit=60, env=env)
    said = dltest.read(os.path.join(work, "run.log"), os.path.join(work, "stdout.txt"))
    if renderer == "opengl" and "GL init: no errors" not in said:
        dltest.skip("skipped: no OpenGL without a screen here")
    return work


def part(data, box):
    """The pixels in a box of a picture that has its top line first."""
    left, top, right, bottom = box
    return [tuple(data[i:i + 3]) for y in range(top, bottom)
            for i in range((y * W + left) * 3, (y * W + right) * 3, 3)]


def frame(work):
    with open(os.path.join(work, "frame.ppm"), "rb") as f:
        return f.read()[15:]


def differ(a, b):
    return sum(max(abs(p - q) for p, q in zip(x, y)) > 24 for x, y in zip(a, b)) / len(a)


if CASE == "start":
    sky = part(frame(play("start", "opengl", "wait:20", 60, ("22",))), (280, 0, 420, 50))
    bright = sum(min(p) > 120 for p in sky) / len(sky)
    print("%.1f%% of the sky is bright" % (100 * bright))
    if bright > 0.05:
        dltest.fail("the sky is not the night sky")
elif CASE == "floor":
    floor = part(frame(play("floor", "opengl", "wait:20", 60)), (10, 280, 200, 330))
    orange = sum(r > 60 and r > 2 * b for r, g, b in floor) / len(floor)
    print("%.1f%% of the floor is orange" % (100 * orange))
    if orange > 0.01:
        dltest.fail("the sky shows through the floor")
elif CASE == "ending":
    shots = "do:screenshot wait:7 " * 7 + "quit"
    for name, keys, box in (("alone", "wait:20 do:exitlevel wait:60 ", (380, 210, 600, 320)),
                            ("coop", "wait:20 pad:1:on pad:2:on wait:5 pad:1:a wait:5 pad:2:start wait:20 "
                                     "do:exitlevel wait:90 ", (200, 70, 340, 230))):
        work = play(name, "opengl", keys + shots, 90000)
        poses = set()
        pictures = sorted(glob.glob(os.path.join(work, "**", "*.bmp"), recursive=True))
        for p in pictures:
            with open(p, "rb") as f:
                data = f.read()
            size = (W * 3 + 3) // 4 * 4  # 24 bits, the bottom line first
            start = len(data) - size * H
            poses.add(b"".join(data[start + size * (H - 1 - y) + box[0] * 3:start + size * (H - 1 - y) + box[2] * 3]
                               for y in range(box[1], box[3])))
        print("%s: %d pictures, %d poses" % (name, len(pictures), len(poses)))
        if name == "coop":
            # where Doom's map has the names of its levels: here is the floor, brown and dark
            ground = part(b"".join(data[start + size * (H - 1 - y):start + size * (H - 1 - y) + W * 3] for y in range(H)),
                          (130, 235, 200, 280))
            letters = sum(max(x) > 170 for x in ground)
            print("%d bright dots on the ground" % letters)
            if letters > 5:
                dltest.fail("there is writing on the picture")
        if len(pictures) != 7 or len(poses) < 2:
            dltest.fail("%s: nothing moves at the end of the level" % name)
elif CASE == "door":
    # The keys go by the clock, and the game first makes up for the time that loading took: walk after that.
    walk = "wait:60 " + PAD + "do:noclip wait:5 pad:1:ly:-32767 wait:76 pad:1:ly:0 wait:30 "
    middle = (270, 100, 370, 200)
    shut = part(frame(play("shut", "opengl", walk + "wait:500", 300)), middle)
    opened = part(frame(play("open", "opengl", walk + "do:runacs=2 wait:500", 300)), middle)
    # stained glass shines at the end of the hall behind it
    glass = [sum(b > 60 and b > g + 25 for r, g, b in x) for x in (shut, opened)]
    print("glass seen: shut %d, open %d; %.0f%% differs" % (glass[0], glass[1], 100 * differ(shut, opened)))
    if glass[0] or glass[1] < 50 or differ(shut, opened) < 0.1:
        dltest.fail("the door is not drawn, or does not open")
elif CASE == "bar":
    numbers = (80, 340, 145, 375)  # below LIFE
    without = part(frame(play("level", "opengl", PAD + "wait:500", 90)), numbers)
    on_map = part(frame(play("map", "opengl", PAD + "pad:1:y wait:500", 90)), numbers)
    print("%.1f%% differs" % (100 * differ(without, on_map)))
    if differ(without, on_map) > 0.01:
        dltest.fail("the map changes what the bar says")
else:
    dltest.fail("no such case")
print("PASS")
