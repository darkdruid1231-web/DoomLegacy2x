#!/usr/bin/env python3
"""Split screen: with 2 to 8 players every view is drawn, in the software renderer.

usage: run_splitscreen.py <DOOM1.WAD> <build dir>
"""
import os

import dltest

WIDTH, HEIGHT = 640, 400


def grid(players):
    """The layout of include/splitlayout.h."""
    cols = 1 if players <= 2 else 2 if players <= 4 else 3 if players <= 6 else 4
    return cols, 2


def pixels(path):
    with open(path, "rb") as f:
        assert f.readline().strip() == b"P6"
        width, height = map(int, f.readline().split())
        f.readline()
        return width, height, f.read()


def main():
    iwad, build = dltest.arg(1), dltest.arg(2)
    dltest.need_game(iwad, build)
    work = dltest.workdir()

    for players in range(2, 9):
        frame = os.path.join(work, "split%d.ppm" % players)
        dltest.run([dltest.exe(build), "-headless", "-width", str(WIDTH), "-height", str(HEIGHT),
                    "-iwad", iwad, "-file", dltest.legacy_wad(build), "-warp", "1", "1",
                    "+splitscreen", str(players - 1), "-framedump", frame, "-frametic", "40"],
                   cwd=work, limit=60, env=dltest.environment(home=work))
        if not os.path.exists(frame):
            dltest.fail("%d players: no frame (the game did not get there)" % players)
        width, height, data = pixels(frame)
        cols, rows = grid(players)
        for view in range(players):
            x0 = (view % cols) * (width // cols)
            y0 = (view // cols) * (height // rows)
            # the lower half of a view: floor and weapon, clear of any console message
            colours = set()
            for y in range(y0 + height // rows // 2, y0 + height // rows, 3):
                for x in range(x0, x0 + width // cols, 3):
                    at = 3 * (y * width + x)
                    colours.add(data[at:at + 3])
            if len(colours) < 16:
                dltest.fail("%d players: view %d is blank" % (players, view + 1))
        print("%d players: every view drawn" % players)


if __name__ == "__main__":
    main()
