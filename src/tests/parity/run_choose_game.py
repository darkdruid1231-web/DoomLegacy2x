#!/usr/bin/env python3
"""Several games on one computer: finding them, choosing one, and saved games for each.

Copies of one IWAD under other names stand for the games.

  first    the first time, with a choice, "Which game?" comes before the title menu
  steam    a game is found in a Steam library, also on a second drive and in capitals
  switch   the game starts again with the chosen one, and later starts take it too
  saves    each game has its own; games saved before that are taken over by the game they are of
  one      with one game nobody is asked

Usage: run_choose_game.py <DOOM1.WAD> <2x dir>
"""
import os
import shutil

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
for f in dltest.exe(d2), dltest.legacy_wad(d2):
    shutil.copy(f, program)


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

alone, who = folder("alone"), folder("somebody")
as_doom(os.path.join(alone, "doom.wad"))
keys, _ = play("wait:20 esc wait:3 quit", where=alone, who=who)
expect(keys, "esc -> Main menu / New game")
print("ok: one")
print("PASS")
