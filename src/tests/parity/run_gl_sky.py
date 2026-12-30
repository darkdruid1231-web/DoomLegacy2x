#!/usr/bin/env python3
"""The sky is the same in OpenGL as in the software renderer: as wide, as high, and it turns alike.
It was hung so low in OpenGL that walls hid its mountains, and squeezed to half its width.

E1M1 without ceilings and with another sky is drawn by both, and the upper part of the pictures compared.

Usage: run_gl_sky.py <DOOM1.WAD> <2x dir>
"""
import os
import struct

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
with open(iwad, "rb") as f:
    data = f.read()
count, at = struct.unpack("<ii", data[4:12])
table = [struct.unpack("<ii8s", data[at + 16 * i:at + 16 * i + 16]) for i in range(count)]
first = [n.rstrip(b"\0") for _, _, n in table].index(b"E1M1")
lumps = [(n.rstrip(b"\0").decode(), data[p:p + s]) for p, s, n in table[first + 1:first + 11]]
level = dict(lumps)
# flat, with low walls, under a sky with lights that no two directions share
level["SECTORS"] = b"".join(struct.pack("<hh8s8shhh", 0, 64, pic, b"F_SKY1", 160, 0, 0)
                            for _, _, pic, _, _, _, _ in struct.iter_unpack("<hh8s8shhh", level["SECTORS"]))


def sky():
    """A picture of 256 x 128 as Doom has them: columns of one post."""
    columns = b""
    for x in range(256):
        light = [4 if (x // 32 * 5 + y // 16 * 3 + x // 32 * (y // 16)) % 7 < 3 else 0 for y in range(128)]
        columns += bytes([0, 128, 0]) + bytes(light) + bytes([0, 255])
    each = 128 + 5
    offsets = struct.pack("<256i", *(8 + 1024 + each * x for x in range(256)))
    return struct.pack("<4h", 256, 128, 0, 0) + offsets + columns


pwad = os.path.join(T, "sky.wad")
dltest.wad(pwad, [("E1M1", b"")] + [(n, level[n]) for n, _ in lumps] + [("SKY1", sky())])
WIDTH, HEIGHT, BLOCK = 640, 400, 16


def shot(renderer, turn):
    """The brightness of the upper third of the view, in blocks."""
    work = os.path.join(T, "%s%d" % (renderer, turn))
    os.mkdir(work)
    env = dltest.environment(work)
    env["SDL_VIDEODRIVER"] = "offscreen"
    frame = os.path.join(work, "frame.ppm")
    # the whole screen, so that the horizon is at the same height
    dltest.run([dltest.exe(d2), "-" + renderer, "-nosound", "-nomonsters", "-width", str(WIDTH), "-height", str(HEIGHT),
                "-iwad", iwad, "-file", dltest.legacy_wad(d2), pwad, "-warp", "1", "1", "+viewsize", "11",
                "-framedump", frame, "-frametic", "250", "-keys",
                "wait:10 pad:1:on wait:5 pad:1:a wait:5 pad:1:rx:32767 wait:%d pad:1:rx:0" % turn],
               cwd=work, log=os.path.join(work, "run.log"), limit=60, env=env)
    said = dltest.read(os.path.join(work, "run.log"), os.path.join(work, "stdout.txt"))
    if not os.path.exists(frame) or (renderer == "opengl" and "GL init: no errors" not in said):
        dltest.skip("skipped: no OpenGL without a screen here")
    with open(frame, "rb") as f:
        pixels = f.read()[-WIDTH * HEIGHT * 3:]
    blocks = []
    for y in range(0, HEIGHT // 3 // BLOCK * BLOCK, BLOCK):
        for x in range(0, WIDTH, BLOCK):
            blocks.append(sum(sum(pixels[((y + j) * WIDTH + x) * 3:((y + j) * WIDTH + x + BLOCK) * 3])
                              for j in range(BLOCK)) / (3.0 * BLOCK * BLOCK))
    return blocks


def apart(a, b):
    """How far two pictures differ, apart from being brighter as a whole."""
    ma, mb = sum(a) / len(a), sum(b) / len(b)
    return sum(abs((x - ma) - (y - mb)) for x, y in zip(a, b)) / len(a)


for turn in (0, 20):
    soft, gl = shot("software", turn), shot("opengl", turn)
    same = apart(soft, gl)
    print("turn %d: apart %.1f" % (turn, same))
    if same > 50:  # about 30 as it is, over 100 when it hangs too low
        dltest.fail("the skies differ")
print("PASS")
