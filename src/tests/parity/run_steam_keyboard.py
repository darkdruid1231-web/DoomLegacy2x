#!/usr/bin/env python3
"""On a Steam Deck a text box asks Steam for its keyboard and sends it away again.

Steam is a running process in the pid file and an xdg-open that writes down what it is asked.

Usage: run_steam_keyboard.py <DOOM1.WAD> <2x dir>
"""
import os
import re
import sys

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
if not sys.platform.startswith("linux"):
    dltest.skip("Steam's keyboard is for the Deck")
T = dltest.workdir()

# to Save Game with a controller, and into the first slot
SAVE = "wait:10 pad:1:on wait:5 pad:1:a wait:5 pad:1:start wait:5 "
OPEN = SAVE + "pad:1:a wait:5 " + "pad:1:dpdown wait:3 " * 2 + "look pad:1:a wait:8 pad:1:a wait:5 "


def play(name, keys, deck=1, steam=True, style="Classic", args=()):
    work = os.path.join(T, name)
    home = os.path.join(work, "home")
    os.makedirs(os.path.join(home, ".steam"))
    asked = os.path.join(work, "asked.txt")
    tool = os.path.join(work, "xdg-open")
    with open(tool, "w") as f:
        f.write('#!/bin/sh\necho "$1" >> "%s"\n' % asked)
    os.chmod(tool, 0o755)
    if steam:
        with open(os.path.join(home, ".steam", "steam.pid"), "w") as f:
            f.write("%d\n" % os.getpid())
    env = dltest.environment(home, SteamDeck=deck)
    env["PATH"] = work + os.pathsep + env.get("PATH", "")
    env["SDL_VIDEODRIVER"] = "dummy"
    log = os.path.join(work, "run.log")
    dltest.run([dltest.exe(d2), "-software", "-nosound", "-nomonsters", "-iwad", iwad, "-file", dltest.legacy_wad(d2),
                "-warp", "1", "1", "+menustyle", style, "-width", "640", "-height", "400", "-framedump", os.path.join(work, "f.ppm"),
                "-frametic", "2000", "-keys", keys + " wait:40 quit"] + list(args), cwd=work, log=log, limit=60, env=env)
    said = dltest.read(log, os.path.join(work, "stdout.txt"))
    return dltest.read(asked).split() if os.path.exists(asked) else [], said, home


asked, said, home = play("deck", OPEN + "type:Co-op:2 wait:5 enter")
print(asked)
m = re.match(r"steam://open/keyboard\?XPosition=(-?\d+)&YPosition=(\d+)&Width=(\d+)&Height=(\d+)&Mode=0$",
             asked[0] if asked else "")
if len(asked) != 2 or not m or asked[1] != "steam://close/keyboard":
    dltest.fail("the keyboard should come and go once: %s\n%s" % (asked, said[-2500:]))
x, y, w, h = map(int, m.groups())
if (x, w) != (0, 640) or not 80 <= y <= 130 or not 20 <= h <= 50:
    dltest.fail("the first slot is not at %s" % ((x, y, w, h),))
saves = [os.path.join(d, f) for d, _, fs in os.walk(home) for f in fs if f.endswith(".sav")]
if len(saves) != 1 or b"Co-op:2" not in open(saves[0], "rb").read():
    dltest.fail("the save is not called Co-op:2: %s" % saves)

for name, keys, more in (("escape", OPEN + "pad:1:b", {}), ("other computer", OPEN + "enter", {"deck": 0}),
                         ("no steam", OPEN + "enter", {"steam": False})):
    asked, said, _ = play(name, keys, **more)
    if len(asked) != (2 if name == "escape" else 0):
        dltest.fail("%s: %s\n%s" % (name, asked, said[-2500:]))
    print("ok:", name)
# the name of a player, in the modern menus
asked, said, home = play("modern", "wait:10 pad:1:deck wait:5 pad:1:start wait:5 " + "pad:1:dpdown wait:3 " * 3 +
                         "pad:1:a wait:5 pad:1:a wait:5 " + "bs " * 15 + "type:Max:2 wait:5 enter look", style="Modern", args=["-splitscreen", "2"])
if "SINGLE PLAYER" not in said and (len(asked) != 2 or "Name = Max:2" not in said):
    dltest.fail("modern: %s\n%s" % (asked, said[-2500:]))
print("PASS")
