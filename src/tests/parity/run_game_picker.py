#!/usr/bin/env python3
"""With several games in the folder and no -iwad the player chooses one, by keys, controller, stick
or touch, and the next start begins at the same one.  One game, or -iwad, asks nothing.

Every game is a copy of the same IWAD: only the file names matter here.

Usage: run_game_picker.py <DOOM1.WAD> <2x dir>
"""
import os
import re
import shutil

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()

# in the picker's order.  One is spelled as in 1995.
GAMES = ["doom.wad", "DOOM1.WAD", "freedoom1.wad"]
CHEX = "chex3.wad"


def folder(name, games):
    work = os.path.join(T, name)
    os.makedirs(os.path.join(work, "home"))
    for game in games:
        shutil.copy(iwad, os.path.join(work, game))
    return work


def play(work, *args):
    env = dltest.environment(os.path.join(work, "home"), SteamDeck=0)
    env["SDL_VIDEODRIVER"] = "dummy"
    log = os.path.join(work, "run.log")
    # Run a copy of the game from the work folder so IWADs beside the real binary
    # (doom2.wad, heretic.wad, ...) are not picked up instead of the test copies.
    local = os.path.join(work, "game")
    if not os.path.isdir(local):
        os.makedirs(local)
        dltest.copy_program(d2, local)
    code = dltest.run([dltest.exe(local), "-software", "-nosound", "-nomonsters", "-window", "-file", dltest.legacy_wad(d2),
                       "-warp", "1", "1", "-keys", "wait:5 quit"] + list(args), cwd=work, log=log, limit=60, env=env)
    return code, dltest.read(log, os.path.join(work, "stdout.txt"))


def expect(what, work, game, *args):
    code, said = play(work, *args)
    # Windows does not care about capitals, and says the name the game looked for
    got = [g for g in GAMES + [CHEX] if re.search(r"queuing '(.*[/\\])?%s'" % re.escape(g), said, re.IGNORECASE)]
    if code != 0 or got != ([game] if game else []):
        dltest.fail("%s: got %s, not %s (exit %d)\n%s" % (what, got, game, code, said[-2500:]))
    print("ok:", what)


w = folder("many", GAMES)
shot = os.path.join(w, "picker.bmp")
expect("the first", w, "doom.wad", "-pickkeys", "shot:%s enter" % shot)
if not os.path.getsize(shot):
    dltest.fail("no picture of the picker")
# a doom.wad this big has the fourth episode
if os.path.getsize(iwad) > 12408292 and "The Ultimate DOOM Startup" not in play(w, "-pickkeys", "enter")[1]:
    dltest.fail("doom.wad was not taken for The Ultimate Doom")
expect("down", w, "DOOM1.WAD", "-pickkeys", "down enter")
expect("remembered", w, "DOOM1.WAD", "-pickkeys", "enter")
expect("around the end", w, "doom.wad", "-pickkeys", "down down enter")
expect("controller", w, "freedoom1.wad", "-pickkeys", "pad:1:on pad:1:dpdown pad:1:dpdown pad:1:a")
expect("stick", w, "DOOM1.WAD", "-pickkeys",
       "pad:1:on pad:1:lx:0 pad:1:lx:0 pad:1:ly:-32767 pad:1:lx:0 pad:1:ly:0 pad:1:lx:0 pad:1:a")
# three rows around the middle of the window
expect("touch", w, "freedoom1.wad", "-pickkeys", "tap:500:620")
expect("quit", w, None, "-pickkeys", "down esc")
expect("quit by controller", w, None, "-pickkeys", "pad:1:on pad:1:b")
expect("-iwad asks nothing", w, "doom.wad", "-iwad", "doom.wad", "-pickkeys", "down enter")
expect("Chex Quest 3", folder("chex", ["DOOM1.WAD", CHEX]), CHEX, "-pickkeys", "down enter")
expect("one game", folder("one", ["DOOM1.WAD"]), "DOOM1.WAD", "-pickkeys", "esc")
print("PASS")
