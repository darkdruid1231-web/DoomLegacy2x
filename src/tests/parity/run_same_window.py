#!/usr/bin/env python3
"""On Windows one window stays from one game to the next, or Discord and OBS, which share it, lose it.

  switch   another game: the same program and the same window
  broken   a game that does not load: back in the one before, still the same
  Then the window is closed, and the program ends.

Usage: run_same_window.py <DOOM1.WAD> <2x dir>
"""
import os
import shutil
import time

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
if os.name != "nt" or not dltest.one_window(d2):
    dltest.skip("skipped: the window is that of another program here")

import ctypes
from ctypes import wintypes

user32 = ctypes.windll.user32
CALLBACK = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
WM_CLOSE = 0x10


def windows(pid):
    """The visible windows with the title of the game, of this program."""
    found = []

    def each(window, _):
        owner, title = wintypes.DWORD(), ctypes.create_unicode_buffer(100)
        user32.GetWindowThreadProcessId(window, ctypes.byref(owner))
        user32.GetWindowTextW(window, title, 100)
        if owner.value == pid and title.value.startswith("Doom Legacy") and user32.IsWindowVisible(window):
            found.append(window)
        return True

    user32.EnumWindows(CALLBACK(each), 0)
    return found


T = dltest.workdir()
program = os.path.join(T, "program")  # the game looks beside the program too, and the build has an IWAD there
os.makedirs(program)
dltest.copy_program(d2, program)
shutil.copy(dltest.legacy_wad(d2), program)


def play(name, other):
    """Starts the one game and changes to the other.  Every window there was has to be the same."""
    here, home = os.path.join(T, name), os.path.join(T, name, "home")
    os.makedirs(home)
    with open(iwad, "rb") as f, open(os.path.join(here, "doom.wad"), "wb") as to:
        to.write(f.read().replace(b"FREEDOOM", b"FREEDOOX"))  # Freedoom is told by a lump
    with open(os.path.join(here, other[0]), "wb") as f:
        f.write(other[1])
    env = dltest.environment(home, headless=False, SDL_AUDIODRIVER="dummy", LEGACY_LOGDIR=here)
    game = dltest.Game([dltest.exe(program), "-software", "-nosound", "-nomusic", "-window", "-file", dltest.legacy_wad(program),
                        "-keys", "wait:20 esc wait:3 right enter"], cwd=here, env=env, log=os.path.join(here, "log.txt"))
    seen, said = [], ""

    def watch(seconds, done):
        nonlocal said
        until = time.time() + seconds
        while time.time() < until and not done():
            for window in windows(game.proc.pid):
                if window not in seen:
                    seen.append(window)
            time.sleep(0.05)
            said = "\n".join(dltest.lines(os.path.join(here, "stdout.txt")))
            if not game.alive():
                dltest.fail("%s: the program has ended with %d\n%s" % (name, game.wait(), said[-3000:]))

    watch(60, lambda: "] = '-iwad'" in said)
    watch(6, lambda: False)
    if len(seen) != 1:
        dltest.fail("%s: %d windows, not one\n%s" % (name, len(seen), said[-3000:]))
    user32.PostMessageW(seen[0], WM_CLOSE, 0, 0)
    code = game.wait()
    if code:
        dltest.fail("%s: ended with %d" % (name, code))
    print("ok: %s" % name)
    return said


with open(iwad, "rb") as f:
    whole = f.read()
said = play("switch", ("freedoom1.wad", whole))
if "-samewindow" not in said or "freedoom1.wad" not in said:
    dltest.fail("the other game did not start:\n" + said[:3000])

# a game by its name, and nothing in it
nothing = b"IWAD" + (1).to_bytes(4, "little") + (12).to_bytes(4, "little") + bytes(8) + b"NOTHING\0"
said = play("broken", ("heretic.wad", nothing))
if "-samewindow" in said or "doom.wad" not in said:
    dltest.fail("not back in the game before:\n" + said[:3000])
print("PASS")
