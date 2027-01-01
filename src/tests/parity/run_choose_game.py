#!/usr/bin/env python3
"""Several games on one computer: finding them, choosing one, and saved games for each.

Copies of one IWAD under other names stand for the games.

  first    the first time, with a choice, "Which game?" comes before the title menu
  steam    a game is found in a Steam library, also on a second drive and in capitals
  switch   the game starts again with the chosen one, and later starts take it too
  window   the same with a window: this program waits until the other one is there, then for its end
  broken   a game that does not load: back in the one before
  saves    each game has its own; games saved before that are taken over by the game they are of
  chex3    Chex Quest 3 is found under its own name, starts, and has saves apart from Chex Quest
  one      with one game nobody is asked

Usage: run_choose_game.py <DOOM1.WAD> <2x dir>
"""
import os
import shutil
import time

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
if os.name == "nt":
    dltest.skip("skipped: the program that follows is another process there")
T = dltest.workdir()


def folder(*parts):
    path = os.path.join(T, *parts)
    os.makedirs(path, exist_ok=True)
    return path


home, here, program = folder("home"), folder("games"), folder("program")
dltest.copy_program(d2, program)
shutil.copy(dltest.legacy_wad(d2), program)
CAME = "-samewindow" if dltest.one_window(d2) else "-handover"  # what the game that comes is told


def as_doom(path):
    """The IWAD of the tests can be Freedoom, which is told by a lump: a copy without its name."""
    with open(iwad, "rb") as f:
        data = f.read()
    with open(path, "wb") as f:
        f.write(data.replace(b"FREEDOOM", b"FREEDOOX"))


steam = folder("home", ".steam", "steam", "steamapps")
drive = folder("drive")
with open(os.path.join(steam, "libraryfolders.vdf"), "w") as f:
    f.write('"libraryfolders"\n{\n\t"0"\n\t{\n\t\t"path"\t\t"%s"\n\t}\n}\n' % drive)
as_doom(os.path.join(here, "doom.wad"))
as_doom(os.path.join(folder("home", ".steam", "steam", "steamapps", "common", "Ultimate Doom", "base"), "DOOMU.WAD"))  # the same game again
shutil.copy(iwad, os.path.join(folder("drive", "steamapps", "common", "Freedoom", "base"), "FREEDOOM1.WAD"))
folder("drive", "steamapps", "common", "Something else")


def play(keys, *args, where=here, who=home):
    """What each key led to.  The program that comes after a change of game goes on for some tics."""
    code = dltest.run([dltest.exe(program), "-headless", "-nosound", "-width", "1024", "-height", "768",
                       "-file", dltest.legacy_wad(program), "-framedump", os.path.join(T, "f.ppm"), "-frametic", "100000",
                       "-keys", keys] + list(args), cwd=where, log=os.path.join(T, "log.txt"), limit=60,
                      env=dltest.environment(who))
    said = dltest.lines(os.path.join(where, "stdout.txt"), os.path.join(T, "log.txt"))
    if code != 0:
        print("\n".join(said[-30:]))
        dltest.fail("the game ended with %d" % code)
    keys = [x for x in said if x.startswith("KEY ")]
    if any("SINGLE PLAYER" in x for x in keys):
        dltest.skip("skipped: built without FreeType, so there are only the classic menus")
    return keys, "\n".join(said)


def expect(keys, *wanted):
    left = iter(keys)
    for want in wanted:
        if not any(x == "KEY " + want for x in left):
            dltest.fail("no '%s' in\n%s" % (want, "\n".join(keys)))


def saved():
    found = []
    for root, _, files in os.walk(home):
        found += [os.path.relpath(os.path.join(root, f), home) for f in files if f.endswith(".sav")]
    return sorted(found)


# two games, not three: Doom is there twice
keys, _ = play("wait:20 esc wait:3 look right right look esc quit")
if not keys[0].startswith("KEY esc -> Which game? / "):
    dltest.fail("not asked: %s" % keys)
expect(keys, "right -> Which game? / Add games", "esc -> Main menu / New game")
if keys[2] == "KEY right -> Which game? / Add games":
    dltest.fail("the game in Steam was not found: %s" % keys)
print("ok: first, steam")

# games saved by an older version, which had one place for all of them
SAVE = "wait:20 esc wait:3 %s enter wait:3 enter wait:3 enter wait:40 esc down enter wait:3 enter wait:30 quit"
play(SAVE % "esc")
mine = os.path.join("saves", "doom", "savegame_0.sav")
at = [f for f in saved() if f.endswith(mine)]
if len(saved()) != 1 or not at:
    dltest.fail("saved in %s" % saved())
legacy = os.path.dirname(os.path.dirname(os.path.dirname(os.path.join(home, at[0]))))
shutil.move(os.path.join(home, at[0]), os.path.join(legacy, "savegame_0.sav"))
shutil.rmtree(os.path.join(legacy, "saves"))
with open(os.path.join(legacy, "savegame_1.sav"), "wb") as f:
    f.write(b"not a saved game")
keys, _ = play("wait:20 esc wait:3 esc wait:3 look quit")
expect(keys, "look -> Main menu / Continue")
if [os.path.relpath(f, os.path.relpath(legacy, home)) for f in saved()] != ["savegame_0.sav", "savegame_1.sav", mine]:
    dltest.fail("not taken over, or lost: %s" % saved())
print("ok: saves of before")

# to the other game: the same program starts again, without the keys, and plays on until -maxtics
keys, said = play("wait:20 esc wait:3 right enter", "-maxtics", "60")
if "FREEDOOM1.WAD" not in said:
    dltest.fail("the other game did not start:\n" + said[-3000:])
keys, said = play("wait:20 esc wait:3 look quit")
if "FREEDOOM1.WAD" not in said or "KEY look -> Main menu / New game" not in keys:
    dltest.fail("it was not remembered, or has the saves of the other one: %s" % keys)
print("ok: switch, saves")

def window(keys, who, where):
    """With windows, though nobody sees them.  What the game that comes says, until the menu is there."""
    env = dltest.environment(who, headless=False)
    env.update(SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy")
    log, out = os.path.join(T, "window.txt"), os.path.join(where, "stdout.txt")
    first = dltest.Game([dltest.exe(program), "-software", "-nosound", "-window", "-width", "1024", "-height", "768",
                            "-file", dltest.legacy_wad(program), "-keys", keys], cwd=where, log=log, env=env)
    until = time.time() + 40
    said = ""
    while time.time() < until and "] = '-iwad'" not in said:
        time.sleep(0.2)
        said = "\n".join(dltest.lines(out))
    time.sleep(4)
    said = "\n".join(dltest.lines(out))
    if not first.alive():
        dltest.fail("the program that was started has ended, and Steam would think the game has\n" + said[-3000:])
    first.stop()
    left = [f for _, _, files in os.walk(who) for f in files if f.startswith("handover")]
    if left:
        dltest.fail("left %s\n%s" % (left, said[-3000:]))
    return said


who = folder("window")
os.makedirs(os.path.join(who, ".steam"))
shutil.copytree(os.path.join(home, ".steam", "steam"), os.path.join(who, ".steam", "steam"))
said = window("wait:20 esc wait:3 right enter", who, here)
if CAME not in said or "FREEDOOM1.WAD" not in said:
    dltest.fail("the other game did not take over:\n" + said[-3000:])
print("ok: window")

there, who = folder("broken"), folder("unlucky")
as_doom(os.path.join(there, "doom.wad"))
with open(os.path.join(there, "heretic.wad"), "wb") as f:  # a game by its name, and nothing in it
    f.write(b"IWAD" + (1).to_bytes(4, "little") + (12).to_bytes(4, "little") + (12).to_bytes(4, "little") +
            (0).to_bytes(4, "little") + b"NOTHING\0")
said = window("wait:20 esc wait:3 right enter", who, there)
if CAME in said or "doom.wad" not in said or "heretic.wad" in said.split("argv", 1)[1]:
    dltest.fail("not back in the game before:\n" + said[-3000:])
print("ok: broken")

chex, who = folder("chex"), folder("cereal")
for name in "chex.wad", "chex3.wad":
    as_doom(os.path.join(chex, name))
keys, _ = play("wait:20 esc wait:3 look right quit", where=chex, who=who)
expect(keys, "look -> Which game? / Chex Quest", "right -> Which game? / Chex Quest 3")
_, said = play("wait:20 esc wait:3 right enter", "-maxtics", "60", where=chex, who=who)
if "chex3.wad" not in said or not any(os.path.isdir(os.path.join(root, "chex3")) for root, _, _ in os.walk(who)):
    dltest.fail("Chex Quest 3 did not start, or has no saves of its own:\n" + said[-3000:])
print("ok: chex3")

alone, who = folder("alone"), folder("somebody")
as_doom(os.path.join(alone, "doom.wad"))
keys, _ = play("wait:20 esc wait:3 quit", where=alone, who=who)
expect(keys, "esc -> Main menu / New game")
print("ok: one")
print("PASS")
