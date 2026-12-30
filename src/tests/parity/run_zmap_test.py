#!/usr/bin/env python3
"""A map in the Hexen format in a Doom game, as Chex Quest 3 has: exits, locks of ZDoom, compact scripts.

Usage: run_zmap_test.py <DOOM1.WAD> <2x dir>

E1M1 is rewritten in that format, with the player in front of a wall that has the line type to try.
"""
import os
import struct
import sys

import dltest

USE = "pad:1:on wait:5 pad:1:a wait:5 pad:1:+a wait:6 pad:1:-a "

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
with open(iwad, "rb") as f:
    data = f.read()
count, at = struct.unpack("<ii", data[4:12])
table = [struct.unpack("<ii8s", data[at + 16 * i:at + 16 * i + 16]) for i in range(count)]
first = [n.rstrip(b"\0") for _, _, n in table].index(b"E1M1")
lumps = [(n.rstrip(b"\0").decode(), data[p:p + s]) for p, s, n in table[first + 1:first + 11]]
level = dict(lumps)
vertexes = list(struct.iter_unpack("<hh", level["VERTEXES"]))
lines = list(struct.iter_unpack("<7H", level["LINEDEFS"]))

# the longest wall that looks east or west; its front is on the right of the way from v1 to v2
walls = [(abs(vertexes[b][1] - vertexes[a][1]), i) for i, (a, b, _, _, _, _, back) in enumerate(lines)
         if back == 0xFFFF and vertexes[a][0] == vertexes[b][0]]
WALL = max(walls)[1]
a, b = (vertexes[v] for v in lines[WALL][:2])
side = 1 if b[1] > a[1] else -1
START = (a[0] + 40 * side, (a[1] + b[1]) // 2, 180 if side == 1 else 0)


def compact():
    """The lump with these two scripts, in the form that ZDoom's compiler writes."""
    code = bytes([167, 0, 53, 21, 0, 0, 0,  # 8: push 0, go to 21 if it is not 0
                  173, 5, 167, 0, 4, 243,   # 15: wait 5 tics, Exit_Normal(0)
                  1, 85, 167, 0, 87, 86, 1])  # 21: end; 22: print string 0, end
    body = code
    chunks = 8 + len(body)
    body += b"SPTR" + struct.pack("<i", 16) + struct.pack("<hBBi", 1, 0, 0, 8) + struct.pack("<hBBi", 2, 1, 0, 22)
    text = b"The script says hello\0"
    strl = struct.pack("<iiii", 0, 1, 0, 16) + text
    body += b"STRL" + struct.pack("<i", len(strl)) + strl
    body += struct.pack("<i", chunks) + b"ACSe"
    # the directory that others see: two scripts that do nothing
    return b"ACS\0" + struct.pack("<i", 8 + len(body)) + body + struct.pack("<iiiii", 0, 0, 0, 0, 0)


def press(name, special, args, keys="", behavior=b"ACS\0\x08\0\0\0" + b"\0" * 8):
    """Uses the wall. Returns what the game said."""
    things = struct.pack("<7h6B", 0, START[0], START[1], 0, START[2], 1, 0x07 | 0x700, 0, 0, 0, 0, 0, 0)
    out = b""
    for i, (v1, v2, flags, _, _, front, back) in enumerate(lines):
        mine = i == WALL
        out += struct.pack("<3H6B2H", v1, v2, flags & 0x1FF | (0x400 if mine else 0), special if mine else 0,
                           *(args if mine else (0,) * 5), front, back)
    work = os.path.join(T, name)
    os.mkdir(work)
    pwad = os.path.join(work, "z.wad")
    new = dict(level, THINGS=things, LINEDEFS=out)
    dltest.wad(pwad, [("E1M1", b"")] + [(n, new[n]) for n, _ in lumps] + [("BEHAVIOR", behavior)])
    log = os.path.join(work, "run.log")
    dltest.run([dltest.exe(d2), "-headless", "-iwad", iwad, "-file", dltest.legacy_wad(d2), pwad, "-nosound", "-warp", "11",
                "-maxtics", "300", "-keys", "wait:40 " + keys + USE + "wait:40 quit"], cwd=work, log=log, limit=30,
               env=dltest.environment(work))
    return dltest.read(log, os.path.join(work, "stdout.txt"))


def left(said):
    return "StartMusic: D_INTER" in said  # the tally at the end of a level


def expect(what, good, said):
    print("%s: %s" % (what, "yes" if good else "NO"))
    if not good:
        print("\n".join(said.splitlines()[-40:]))
        sys.exit(1)


PLAIN = (0,) * 5
said = press("exit", 243, PLAIN)
expect("Exit_Normal ends the level", left(said), said)

said = press("script", 80, (1, 0, 0, 0, 0), behavior=compact())
expect("a compact script starts with the map", "opening ACS (script 2)" in said and "unknown opcode" not in said, said)
expect("a compact script waits and ends the level", left(said), said)

# lock 129 is a red key, 130 a blue one; the cheat gives all keys
said = press("locked", 83, (1, 0, 0, 0, 129), behavior=compact())
expect("a red lock holds without a key", not left(said), said)
said = press("unlocked", 83, (1, 0, 0, 0, 130), "type:idkfa wait:5 ", compact())
expect("a blue lock opens with one", left(said), said)
print("PASS")
