#!/usr/bin/env python3
"""The menu works with a finger, the mouse and the left stick, and the picture behind it is dark
right to the edges.

These are the classic menus; run_modern_menus.py has the new ones.  Places are in thousandths of the window.  Software needs no screen for this, OpenGL is left out
where it cannot draw without one.

Usage: run_menu_pointer.py <DOOM1.WAD> <2x dir>
"""
import os

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()


def play(name, renderer, keys, *args, driver="offscreen", **more):
    work = os.path.join(T, name)
    os.mkdir(work)
    env = dltest.environment(home=work, SteamDeck=0)
    env["SDL_VIDEODRIVER"] = driver
    if keys:
        args += ("-keys", keys)
    log = os.path.join(work, "run.log")
    dltest.run([dltest.exe(d2), renderer, "-nosound", "-nomonsters", "-iwad", iwad, "-file", dltest.legacy_wad(d2),
                "-warp", "1", "1", "+menustyle", "Classic"] + list(args), cwd=work, log=log, limit=60, env=env)
    said = dltest.read(*[f for f in (log, os.path.join(work, "stdout.txt")) if os.path.exists(f)])
    return said, [line.split(" -> ", 1) for line in said.splitlines() if line.startswith("KEY ") and " -> " in line]


def follow(name, renderer, steps, **more):
    """Do the steps, each (key, the menu after it or None)."""
    size = ("-framedump", os.path.join(T, name + ".ppm"), "-frametic", "2000", "-width", "640", "-height", "400")
    said, keys = play(name, renderer, "wait:10 " + " ".join(k for k, _ in steps) + " quit", *size, **more)
    if renderer == "-opengl" and "GL init: no errors" not in said:
        return False
    if len(keys) < len(steps):
        dltest.fail("%s: only %d of %d steps\n%s" % (name, len(keys), len(steps), said[-2000:]))
    for (key, wanted), (_, got) in zip(steps, keys):
        if wanted is not None and wanted not in got:
            dltest.fail("%s: after %s it shows '%s', not '%s'" % (name, key, got, wanted))
    print("ok:", name)
    return True


MAIN, OPTIONS, VIDEO = "Main menu / ", "OPTIONS / Setup Players", "OPTIONS / Renderer"
finger = [("esc", MAIN), ("tap:500:570", OPTIONS), ("tap:500:460", VIDEO),
          ("tap:500:515", "choose: Uncapped"), ("tap:780:640", "OPTIONS / FPS Limit"),
          ("tap:500:515", "choose: 45"), ("tap:300:900", "OPTIONS / FPS Limit"),  # beside the list: unchanged
          ("tap:500:515", "choose: 45"), ("esc", "OPTIONS / FPS Limit"),
          ("swipe:500:800:500:300", None), ("tap:500:240", None),
          ("tap:120:40", "OPTIONS / Video Options"), ("tap:120:40", MAIN),
          ("tap:500:770", "message: "), ("esc", MAIN + "QUIT"),
          ("tap:120:40", MAIN + "QUIT"), ("tap:120:40", "closed")]  # the first touch brings BACK
for renderer in ("-software", "-opengl"):
    follow("finger" + renderer, renderer, finger)
    follow("mouse" + renderer, renderer, [("esc", MAIN), ("click:500:570", OPTIONS), ("click:500:460", VIDEO)])

# yes and no: how high they are depends on the game's message, so go down until one is hit
rows = range(500, 700, 25)
answers = {}
for side, x in ("yes", 360), ("no", 640):
    said, keys = play(side, "-software", "wait:10 esc tap:500:770 " +
                      " ".join("tap:%d:%d look" % (x, y) for y in rows) + " quit",
                      "-framedump", os.path.join(T, side + ".ppm"), "-frametic", "2000", "-width", "640", "-height", "400")
    answers[side] = [got for key, got in keys if key.startswith("KEY tap")]
closed = [a for a in answers["no"] if "message" not in a]
if not closed or MAIN + "QUIT" not in closed[0]:
    dltest.fail("no does not go back to the menu: %s" % answers["no"])
if not all("message" in a for a in answers["yes"]) or len(answers["yes"]) > len(rows):
    dltest.fail("yes does not quit: %s" % answers["yes"])
print("ok: yes and no")

# a slider goes where it is touched, a long list where it is pushed
work = "slider"
said, _ = play(work, "-software", "wait:10 esc tap:500:570 tap:500:460 tap:560:700 tap:500:570 quit",
               "-framedump", os.path.join(T, "s.ppm"), "-frametic", "2000", "-width", "640", "-height", "400")
config = dltest.read(os.path.join(T, work, "legacy", "config.cfg"))
size = [int(line.split('"')[1]) for line in config.splitlines() if line.startswith("viewsize ")]
if not size or not 3 <= size[0] <= 7:
    dltest.fail("the screen size slider did not go where it was touched: %s" % size)
print("ok: slider")

said, keys = play("stick", "-headless", "wait:20 pad:1:on wait:5 pad:1:a wait:5 pad:1:start wait:5 pad:1:ly:32767 "
                  "wait:3 pad:1:ly:0 pad:1:ly:32767 wait:3 pad:1:ly:0 pad:1:a pad:1:ly:32767 wait:45 pad:1:ly:0 look "
                  "pad:1:b look quit", driver="dummy")
at = [got for _, got in keys]
held = at[-4]  # held for 45 tics it goes on well past the second row
if "Main menu / OPTIONS" not in at or not held.startswith("OPTIONS / ") or "Setup" in held or "Input" in held:
    dltest.fail("the stick does not work the menu: %s" % at)
if MAIN not in at[-1]:
    dltest.fail("B does not go back: %s" % at)
print("ok: stick")


def sides(renderer, keys):
    name = "sides%s%s" % (renderer, "menu" if keys else "")
    frame = os.path.join(T, name + ".ppm")
    said, _ = play(name, renderer, keys, "-framedump", frame, "-frametic", "60", "-width", "640", "-height", "400")
    if renderer == "-opengl" and "GL init: no errors" not in said:
        return None
    with open(frame, "rb") as f:
        data = f.read()[15:]
    total = lambda x0, x1: sum(sum(data[(y * 640 + x0) * 3:(y * 640 + x1) * 3]) for y in range(100, 390))
    return total(0, 40), total(600, 640)


for renderer in ("-software", "-opengl"):
    light, dark = sides(renderer, None), sides(renderer, "wait:10 esc")
    if light is None:
        continue
    print("%s: the sides are %s, %s behind the menu" % (renderer, light, dark))
    if any(d > 0.75 * l for l, d in zip(light, dark)):
        dltest.fail("the sides are not dark behind the menu")
print("PASS")
