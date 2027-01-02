#!/usr/bin/env python3
"""Makes the big levels for assault that come with the game, and their pictures.

  make_assault_maps.py <folder for the lumps> <any Doom WAD, for its palette> [zdbsp]
                                                needs the numpy and shapely modules and zdbsp

What a level uses of the game's own pictures is in the shareware Doom, and so in every Doom and Doom II.
"""

import os
import struct
import subprocess
import sys
import tempfile

import numpy as np

import art
import dam
from level import pack, stair_rail, unpack

LEVELS = {"DAM": (dam.dam, "SKYDAM")}


def patch(picture, number):
    """a picture in Doom's own format, which the game repeats along a wall"""
    h, w, depth = picture.shape
    columns = []
    for x in range(w):
        column, y = b"", 0
        while y < h:
            if depth == 4 and picture[y, x, 3] < 128:
                y += 1
                continue
            end = y
            while end < h and end - y < 128 and (depth == 3 or picture[end, x, 3] >= 128):
                end += 1
            column += bytes((y, end - y, 0)) + bytes(number[tuple(p)] for p in picture[y:end, x, :3].tolist()) + b"\0"
            y = end
        columns.append(column + b"\xff")
    at, table = 8 + 4 * w, b""
    for c in columns:
        table += struct.pack("<i", at)
        at += len(c)
    return struct.pack("<4h", w, h, 0, 0) + table + b"".join(columns)


def main():
    out, wad, zdbsp = sys.argv[1], sys.argv[2], (sys.argv[3:] or ["zdbsp"])[0]
    palette = dict(unpack(wad))["PLAYPAL"][:768]
    number = {tuple(c): i for i, c in reversed(list(enumerate(np.frombuffer(palette, np.uint8).reshape(256, 3).tolist())))}
    pictures, used = art.main(palette), set()
    for name, (draw, sky) in LEVELS.items():
        level = draw()
        with tempfile.TemporaryDirectory() as work:
            raw, built = os.path.join(work, "raw.wad"), os.path.join(work, "built.wad")
            pack(raw, [("MAP01", b"")] + level.lumps())
            subprocess.run([zdbsp, "-q", "-R", "-o", built, raw], check=True)
            lumps = unpack(built)[1:]
        for lump, data in lumps:
            # the game makes these two itself
            with open(os.path.join(out, "%s_%s.lmp" % (name, lump)), "wb") as f:
                f.write(b"" if lump in ("REJECT", "BLOCKMAP") else data)
        used |= {sky, "DLFIELD"} | {p for a in level.areas for p in (a.flat, a.top, a.wall, a.riser)}
        used |= {d[k] for d in level.decks for k in ("flat", "under", "side")} | {r["tex"] for r in level.rails}
        for tex, rise in {(r["tex"], r["rise"]) for r in level.rails if r.get("rise")}:
            for up in (True, False):
                pictures[stair_rail(tex, rise, up)] = art.slanted(pictures[tex], *rise, up)
                used.add(stair_rail(tex, rise, up))
        print(name, "%d things, %d bytes" % (len(level.deco), sum(len(d) for n, d in lumps if n not in ("REJECT", "BLOCKMAP"))))
    for name in sorted(used & set(pictures)):
        with open(os.path.join(out, name + ".lmp"), "wb") as f:
            f.write(patch(pictures[name], number))
    print("pictures", *sorted(used & set(pictures)))


if __name__ == "__main__":
    main()
