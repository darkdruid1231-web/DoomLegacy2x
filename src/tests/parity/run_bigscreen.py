#!/usr/bin/env python3
"""The software renderer at large sizes: the frame comes out at the size asked for, up to 4K, and
the status bar uses whole pixels that keep Doom's 1.2 shape, centered, with the sides filled.

usage: run_bigscreen.py <DOOM1.WAD> <build dir>
"""
import os

import dltest

# 1366 is not a multiple of 8: the view is narrower than the screen, with no room for a frame round it
SIZES = [(1366, 768), (1920, 1080), (2560, 1440), (3440, 1440), (3840, 2160)]


def pixels(path):
    with open(path, "rb") as f:
        assert f.readline().strip() == b"P6"
        width, height = map(int, f.readline().split())
        f.readline()
        return width, height, f.read()


def pick(width, height, virt_h=42):
    """The same choice as UI_PickAspectScale."""
    max_x = width // 320
    for x in range((max_x // 5) * 5, 4, -5):
        y = x * 6 // 5
        if y * virt_h <= height:
            return x, y
    for x in range(max_x, 0, -1):
        y = max(1, int(x * 1.2 + 0.5))
        while y > 1 and y * virt_h > height:
            y -= 1
        if y * virt_h <= height:
            return x, y
    return 1, 1


def bar(frame):
    """The status bar brought back to 320x32, one sample from the middle of each original pixel."""
    width, height, data = frame
    sx, sy = pick(width, height)
    left, top = (width - 320 * sx) // 2, height - 32 * sy
    at = [3 * ((top + y * sy + sy // 2) * width + int(left + (x + 0.5) * sx)) for y in range(32) for x in range(320)]
    return [data[a:a + 3] for a in at]


def main():
    iwad, build = dltest.arg(1), dltest.arg(2)
    dltest.need_game(iwad, build)
    work = dltest.workdir()

    def shot(width, height, extra=()):
        name = "%dx%d%s" % (width, height, "".join(extra).replace(" ", ""))
        frame = os.path.join(work, name.replace("/", "_") + ".ppm")
        dltest.run([dltest.exe(build), "-headless", "-width", str(width), "-height", str(height),
                    "-iwad", iwad, "-file", dltest.legacy_wad(build), "-warp", "1", "1",
                    "-framedump", frame, "-frametic", "40"] + list(extra),
                   cwd=work, limit=120, env=dltest.environment(home=os.path.join(work, name)))
        if not os.path.exists(frame):
            dltest.fail("%s: no frame" % name)
        got = pixels(frame)
        if got[:2] != (width, height):
            dltest.fail("%s: the frame is %dx%d" % ((name,) + got[:2]))
        return got

    # the same bar, pixel for pixel, at every size
    reference = bar(shot(640, 400))
    for width, height in SIZES:
        got = bar(shot(width, height))
        different = sum(a != b for a, b in zip(reference, got))
        if different > len(reference) // 50:
            dltest.fail("%dx%d: the status bar differs in %d of %d places"
                        % (width, height, different, len(reference)))
        print("%dx%d: drawn, status bar aspect-correct" % (width, height))


if __name__ == "__main__":
    main()
