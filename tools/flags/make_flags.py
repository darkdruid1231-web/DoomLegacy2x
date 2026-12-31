#!/usr/bin/env python3
"""Draws the flags of capture the flag, as sprites for legacy.wad.

    make_flags.py doom2.wad heretic.wad hexen.wad ../../src/resources

Nothing is copied from the games: their palettes only tell which number a color has there.
Names: FL (Doom), FH (Heretic) or FX (Hexen), B or R for the side, G and the
frame: A to D wave in the base, E is carried, F lies on the floor.
"""
import math
import os
import struct
import sys

W, H, POLE = 44, 66, 6
CLOTH = {"B": [(12, 16, 90), (20, 28, 150), (32, 44, 205), (62, 78, 245), (120, 134, 255)],
         "R": [(84, 6, 4), (138, 12, 8), (190, 22, 14), (232, 48, 34), (255, 116, 96)]}
WOOD = [(70, 50, 34), (120, 90, 62), (172, 138, 98)]
IRON = [(48, 48, 50), (96, 96, 100), (150, 150, 156)]


def palette(wad):
    d = open(wad, "rb").read()
    n, at = struct.unpack("<ii", d[4:12])
    for i in range(n):
        s, z, name = struct.unpack("<ii8s", d[at + 16 * i:at + 16 * i + 16])
        if name.rstrip(b"\0") == b"PLAYPAL":
            return [tuple(d[s + 3 * k:s + 3 * k + 3]) for k in range(256)]


def nearest(pal, c):
    return min(range(256), key=lambda i: sum(w * (a - b) ** 2 for w, a, b in zip((3, 4, 2), pal[i], c)))


def standing(side, phase, top=2, cloth=30):
    """{(x, y): color}; the cloth waves more the farther it is from the pole."""
    p = {}
    for y in range(top, H - 2):
        for x in range(3):
            p[POLE + x, y] = WOOD[2 - x]
    for x in range(-1, 4):
        p[POLE + x, top - 1] = p[POLE + x, top] = IRON[2 if x < 1 else 1]
    for r, y in ((5, H - 2), (6, H - 1)):
        for x in range(1 - r, 2 + r):
            p[POLE + x, y] = IRON[1 if x < 0 else 0]
    for x in range(cloth):
        far = x / cloth
        angle = phase * math.pi / 2 - x * 0.36
        drop = round(3.2 * far * math.sin(angle) + 3 * far)
        light = math.cos(angle) * min(1, 3 * far)
        for y in range(21):
            shade = 2 + round(1.45 * light) - (y > 18) + (y < 1)
            if x in (cloth // 2 - 2, cloth // 2 + 1) and y % 20:  # two seams
                shade -= 1
            p[POLE + 3 + x, top + 2 + y + drop] = CLOTH[side][max(0, min(4, shade))]
    return p


def lying(side):
    """Fallen over: the pole on the floor, the cloth in folds before it."""
    p = {}
    for x in range(W - 2):
        for y in range(3):
            p[1 + x, H - 14 + y + x // 9] = WOOD[2 - y]
    for x in range(26):
        deep = round(6 + 3 * math.sin(x * 0.7) + (4 if 6 < x < 20 else 0))
        for y in range(deep):
            shade = 2 + round(1.5 * math.sin(x * 0.7 + y * 0.5)) - (y > deep - 2)
            p[3 + x, H - 12 + x // 9 + y] = CLOTH[side][max(0, min(4, shade))]
    return {(x, min(y, H - 1)): c for (x, y), c in p.items()}


def patch(pixels, pal, left, top):
    columns = []
    for x in range(W):
        col, y = b"", 0
        while y < H:
            if (x, y) not in pixels:
                y += 1
                continue
            run = []
            start = y
            while y < H and (x, y) in pixels:
                run.append(nearest(pal, pixels[x, y]))
                y += 1
            col += bytes([start, len(run), run[0]]) + bytes(run) + bytes([run[-1]])
        columns.append(col + b"\xff")
    out, at = struct.pack("<4h", W, H, left, top), 8 + 4 * W
    for c in columns:
        out += struct.pack("<i", at)
        at += len(c)
    return out + b"".join(columns)


def main():
    out = sys.argv[4]
    for game, wad in zip("LHX", sys.argv[1:4]):
        pal = palette(wad)
        for side in "BR":
            frames = [standing(side, k) for k in range(4)] + [standing(side, 1, 2, 22), lying(side)]
            for name, pixels in zip("ABCDEF", frames):
                left = W // 2 if name == "F" else POLE + 1
                lump = "F%s%sG%s0" % (game, side, name)
                with open(os.path.join(out, lump + ".lmp"), "wb") as f:
                    f.write(patch(pixels, pal, left, H - (0 if name != "F" else 2)))
    if len(sys.argv) > 5:  # a sheet to look at
        from PIL import Image
        im = Image.new("RGB", (W * 6, H * 6), (70, 66, 60))
        for row, wad in enumerate(sys.argv[1:4]):
            pal = palette(wad)
            for s, side in enumerate("BR"):
                frames = [standing(side, k) for k in range(4)] + [standing(side, 1, 2, 22), lying(side)]
                for k, pixels in enumerate(frames):
                    for (x, y), c in pixels.items():
                        im.putpixel((k * W + x, (row * 2 + s) * H + y), pal[nearest(pal, c)])
        im.resize((im.width * 4, im.height * 4), 0).save(sys.argv[5])


main()
