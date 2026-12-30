#!/usr/bin/env python3
"""A Steam Deck starts with OpenGL, other computers in software; -opengl and -software decide.
Settings made in software are taken along the first time, and where OpenGL does not work the
Deck gets the software renderer.

Usage: run_deck_opengl.py <DOOM1.WAD> <2x dir>
"""
import os
import time

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()


def start(name, deck, *args, driver="offscreen", saved=()):
    """Which renderer the game starts with, and what it says."""
    work = os.path.join(T, name)
    os.makedirs(os.path.join(work, "legacy"))
    for file, text in saved:
        dltest.write(os.path.join(work, "legacy", file), text)
    env = dltest.environment(home=work, SteamDeck=deck)
    env["SDL_VIDEODRIVER"] = driver
    ask = os.path.join(work, "ask.cfg")
    dltest.write(ask, "viewsize\n")
    logs = [os.path.join(work, f) for f in ("run.log", "stdout.txt", "stderr.txt")]
    game = dltest.Game([dltest.exe(d2), "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(d2),
                        "-warp", "1", "1", "+exec", ask] + list(args), cwd=work, log=logs[0], limit=40, env=env)
    while True:
        said = dltest.read(*[f for f in logs if os.path.exists(f)])
        gl, soft = "GL init: no errors" in said, "I_StartupGraphics: windowed" in said
        if '"viewsize" is' in said and (gl or soft):
            game.stop(hard=True)  # without a screen some of them grow by 100 MB a second
            return ("OpenGL" if gl else "software"), said
        if not game.alive():
            return "nothing", said
        time.sleep(0.2)


def expect(renderer, name, *args, **more):
    got, said = start(name, *args, **more)
    print("%-10s %s" % (name, got))
    if got != renderer:
        dltest.fail("%s: %s instead of %s" % (name, got, renderer))
    return said


# -headless needs no screen, and nobody to say so, on any computer
for deck in ("0", "1", None):
    work = os.path.join(T, "headless%s" % deck)
    os.mkdir(work)
    env = {k: v for k, v in dltest.environment(home=work, headless=False).items()
           if k not in ("SteamDeck", "SDL_VIDEODRIVER", "SDL_AUDIODRIVER", "DISPLAY", "WAYLAND_DISPLAY")}
    if deck:
        env["SteamDeck"] = deck
    dump = os.path.join(work, "dump.txt")
    dltest.run([dltest.exe(d2), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(d2),
                "-warp", "1", "1", "-maxtics", "5", "-statedump", dump],
               cwd=work, log=os.path.join(work, "run.log"), limit=30, env=env)
    if not os.path.exists(dump) or not dltest.blocks(dump):
        dltest.fail("-headless does not run (SteamDeck=%s)" % deck)

if start("asked", 0, "-opengl")[0] != "OpenGL":
    dltest.skip("skipped: no OpenGL without a screen here")
expect("software", "pc", 0)
expect("OpenGL", "deck", 1)
expect("software", "refused", 1, "-software")
expect("software", "nogl", 1, driver="dummy")
said = expect("OpenGL", "moved", 1, saved=[("config.cfg", 'viewsize "8"\n')])
if '"viewsize" is "8"' not in said:
    dltest.fail("the settings made in software are lost")
said = expect("OpenGL", "kept", 1, saved=[("config.cfg", 'viewsize "8"\n'), ("glconfig.cfg", 'viewsize "9"\n')])
if '"viewsize" is "9"' not in said:
    dltest.fail("the OpenGL settings were overwritten")

# the menu's choice counts from the next start on, unless a switch says otherwise
for name, deck, choice, then in ("to_gl", 0, "OpenGL", "OpenGL"), ("to_soft", 1, "Software", "software"), \
                                ("to_default", 1, "Default", "OpenGL"):
    file = [("renderer.cfg", choice + "\n")]
    expect(then, name, deck, saved=file)
    if choice != "Default":
        expect("software" if then == "OpenGL" else "OpenGL", name + "_switch", deck,
               "-software" if then == "OpenGL" else "-opengl", saved=file)
work = os.path.join(T, "menu")
os.makedirs(os.path.join(work, "legacy"))
dltest.run([dltest.exe(d2), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(d2),
            "-warp", "1", "1", "+menustyle", "Classic", "-keys", "wait:10 esc down down enter down down down down down enter look enter down down enter "
            "wait:10 look quit"], cwd=work, limit=30,
           env=dltest.environment(home=work, SteamDeck=0))
if dltest.read(os.path.join(work, "legacy", "renderer.cfg")).strip() != "OpenGL":
    dltest.fail("the choice is not saved")
if "OpenGL will be used" not in dltest.read(os.path.join(work, "stdout.txt")):
    dltest.fail("nobody is told when the choice counts")
print("PASS")
