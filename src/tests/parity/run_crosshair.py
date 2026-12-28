#!/usr/bin/env python3
"""The crosshair follows the player's setting and is left off demos (software renderer).

1.48.18 hu_stuff.c: "draw the crosshair, not when viewing demos nor with chasecam", and nothing
with the setting at Off, which is the default.

usage: run_crosshair.py <DOOM1.WAD> <build dir>
"""
import os

import dltest

WIDTH, HEIGHT = 640, 400


def pixels(path):
    with open(path, "rb") as f:
        assert f.readline().strip() == b"P6"
        f.readline()
        f.readline()
        return f.read()


def changed(a, b):
    """The box holding every pixel that differs, or None."""
    at = [i // 3 for i in range(len(a)) if a[i] != b[i]]
    if not at:
        return None
    xs, ys = [p % WIDTH for p in at], [p // WIDTH for p in at]
    return min(xs), min(ys), max(xs), max(ys)


def main():
    iwad, build = dltest.arg(1), dltest.arg(2)
    dltest.need_game(iwad, build)
    work = dltest.workdir()

    # "+player 0 crosshair 1" would reach the command as one argument; a script does not
    script = os.path.join(work, "on.cfg")
    dltest.write(script, "player 0 crosshair 1\n")
    on = ["+exec", script]

    def shot(name, extra):
        frame = os.path.join(work, name + ".ppm")
        dltest.run([dltest.exe(build), "-headless", "-width", str(WIDTH), "-height", str(HEIGHT),
                    "-iwad", iwad, "-file", dltest.legacy_wad(build), "-framedump", frame,
                    "-frametic", "40"] + extra,
                   cwd=work, limit=60, env=dltest.environment(home=os.path.join(work, name)))
        if not os.path.exists(frame):
            dltest.fail("%s: no frame" % name)
        return pixels(frame)

    play = ["-warp", "1", "1"]
    box = changed(shot("play_off", play), shot("play_on", play + on))
    if not box:
        dltest.fail("in play, switching the crosshair on changes nothing")
    x0, y0, x1, y1 = box
    if x0 < WIDTH // 2 - 40 or x1 > WIDTH // 2 + 40 or y1 - y0 > 80:
        dltest.fail("in play, more than the crosshair changed: %s" % (box,))

    demo = ["-playdemo", "demo1"]
    box = changed(shot("demo_off", demo), shot("demo_on", demo + on))
    if box:
        dltest.fail("a demo shows the crosshair: %s" % (box,))
    print("PASS")


if __name__ == "__main__":
    main()
