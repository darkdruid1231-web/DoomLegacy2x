#!/usr/bin/env python3
"""The software renderer at large sizes: the frame comes out at the size asked for, up to 4K, and
the status bar is enlarged with the screen (the "Scale status bar" setting, on by default).  It fills
the width, or keeps its shape in the middle with "Stretch status bar" off.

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


def bar(frame, stretched):
    """The status bar brought back to 320x32, one sample from the middle of each original pixel."""
    width, height, data = frame
    sx, sy = width / 320 if stretched else width // 320, height // 200
    left, top = (width - 320 * sx) / 2, height - 32 * sy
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
    reference = bar(shot(640, 400), True)
    for width, height in SIZES:
        for stretched in (True, False):
            how = "stretched" if stretched else "in its own shape"
            got = bar(shot(width, height, () if stretched else ("+stretchstatusbar", "0")), stretched)
            different = sum(a != b for a, b in zip(reference, got))
            if different > len(reference) // 50:
                dltest.fail("%dx%d: the status bar %s differs in %d of %d places"
                            % (width, height, how, different, len(reference)))
            print("%dx%d: drawn, status bar %s" % (width, height, how))


if __name__ == "__main__":
    main()
