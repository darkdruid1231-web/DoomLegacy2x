#!/usr/bin/env python3
"""Draws the posts of domination and the lamps of their rings, as sprites for legacy.wad.

    make_posts.py doom2.wad heretic.wad hexen.wad ../../src/resources [sheet.png]

Nothing is copied from the games: their palettes only tell which number a color has there.
Names: DL (Doom), DH (Heretic) or DX (Hexen), PO and the frame: A to C are a post that
nobody, blue or red has, D to F a lamp of the ring in the same three.
"""
import os
import struct
import sys

METAL = [(40, 40, 44), (78, 78, 84), (124, 124, 132), (170, 170, 178)]
LIGHT = [[(110, 104, 98), (170, 162, 154), (222, 214, 204), (255, 250, 240)],
         [(20, 28, 150), (32, 44, 205), (78, 96, 255), (180, 192, 255)],
         [(138, 12, 8), (205, 24, 14), (255, 64, 48), (255, 176, 156)]]


def palette(wad):
    d = open(wad, "rb").read()
    n, at = struct.unpack("<ii", d[4:12])
    for i in range(n):
        s, z, name = struct.unpack("<ii8s", d[at + 16 * i:at + 16 * i + 16])
        if name.rstrip(b"\0") == b"PLAYPAL":
            return [tuple(d[s + 3 * k:s + 3 * k + 3]) for k in range(256)]


def nearest(pal, c):
    return min(range(256), key=lambda i: sum(w * (a - b) ** 2 for w, a, b in zip((3, 4, 2), pal[i], c)))


def post(side):
    """A foot, a pole and a lamp on top: ({(x, y): color}, width, height)."""
    p, w, h = {}, 26, 56

    def box(x0, x1, y0, y1, colors):
        for x in range(x0, x1):
            for y in range(y0, y1):
                k = (x - x0) / max(1, x1 - x0 - 1)
                p[x, y] = colors[2 if k < 0.3 else 1 if k < 0.7 else 0]

    box(3, 23, 52, 56, METAL)
    box(6, 20, 49, 52, METAL[1:])
    box(10, 16, 18, 49, METAL)
    box(7, 19, 16, 19, METAL[1:])
    for y in range(16):
        for x in range(26):
            d = ((x - 12.5) / 9.0) ** 2 + ((y - 8) / 8.0) ** 2
            if d <= 1:
                shine = ((x - 9) / 9.0) ** 2 + ((y - 5) / 8.0) ** 2
                p[x, y] = LIGHT[side][3 if shine < 0.07 else 2 if shine < 0.5 else 1 if d < 0.75 else 0]
    return p, w, h


def lamp(side):
    p, w, h = {}, 10, 7
    for y in range(h):
        for x in range(w):
            d = ((x - 4.5) / 5.0) ** 2 + ((y - 3) / 3.6) ** 2
            if d <= 1:
                p[x, y] = LIGHT[side][3 if d < 0.12 else 2 if d < 0.5 else 1 if d < 0.8 else 0]
    for x in range(1, 9):
        p[x, 6] = METAL[0]
    return p, w, h


def patch(picture, pal):
    pixels, w, h = picture
    columns = []
    for x in range(w):
        col, y = b"", 0
        while y < h:
            if (x, y) not in pixels:
                y += 1
                continue
            run = []
            start = y
            while y < h and (x, y) in pixels:
                run.append(nearest(pal, pixels[x, y]))
                y += 1
            col += bytes([start, len(run), run[0]]) + bytes(run) + bytes([run[-1]])
        columns.append(col + b"\xff")
    out, at = struct.pack("<4h", w, h, w // 2, h), 8 + 4 * w
    for c in columns:
        out += struct.pack("<i", at)
        at += len(c)
    return out + b"".join(columns)


def main():
    out = sys.argv[4]
    frames = [post(s) for s in range(3)] + [lamp(s) for s in range(3)]
    for game, wad in zip("LHX", sys.argv[1:4]):
        pal = palette(wad)
        for name, picture in zip("ABCDEF", frames):
            with open(os.path.join(out, "D%sPO%s0.lmp" % (game, name)), "wb") as f:
                f.write(patch(picture, pal))
    if len(sys.argv) > 5:  # a sheet to look at
        from PIL import Image
        im = Image.new("RGB", (32 * 6, 60), (70, 66, 60))
        pal = palette(sys.argv[1])
        for k, (pixels, w, h) in enumerate(frames):
            for (x, y), c in pixels.items():
                im.putpixel((k * 32 + x, y), pal[nearest(pal, c)])
        im.resize((im.width * 4, im.height * 4), 0).save(sys.argv[5])


main()
