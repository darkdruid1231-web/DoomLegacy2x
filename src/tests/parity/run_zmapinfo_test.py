#!/usr/bin/env python3
"""A MAPINFO in the style of ZDoom, as Chex Quest 3 has: maps by name, texts from LANGUAGE.

Usage: run_zmapinfo_test.py <DOOM1.WAD> <2x dir>
"""
import os
import struct
import sys

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
info = os.path.join(T, "mi.txt")
pwad = os.path.join(T, "z.wad")

# a copy of E1M1 as MYLEVEL: Freedoom, which stands in for Doom in CI, has its own names for the maps of Doom
with open(iwad, "rb") as f:
    data = f.read()
count, at = struct.unpack("<ii", data[4:12])
lumps = [struct.unpack("<ii8s", data[at + 16 * i:at + 16 * i + 16]) for i in range(count)]
first = [n.rstrip(b"\0") for _, _, n in lumps].index(b"E1M1")
copy = [("MYLEVEL", b"")] + [(n.rstrip(b"\0").decode(), data[p:p + s]) for p, s, n in lumps[first + 1:first + 11]]

dltest.wad(pwad, copy + [("LANGUAGE", '''
/* a comment = "no"; */
[fra]
NAME_1 = "Le Hangar";
[enu default]
NAME_1 = "The first" // a comment
         " map";
NAME_2 = "The second map";
'''), ("MAPINFO", '''
// a comment
clearepisodes
episode E1M2
picname M_EPI2

map E1M1 lookup NAME_1
levelnum 1
titlepatch WILV01
next E1M2
secretnext E1M3
sky1 SKY1 0
cluster 1
par 110
//next E1M3

map E1M2 lookup "NAME_2"
levelnum 2
next EndGame1
secretnext E1M9
cluster 1
nointermission

map TITLEMAP "No number"
cluster 2

map MYLEVEL lookup name_1
levelnum 40
next E1M3
par 77
cluster 2

map E1M3 "The third map"
next E1M1
secretnext NOMAP
cluster 2

clusterdef 1
exittext lookup NAME_1
'''.replace("\n", "\r\n"))])


def check(number, *expected):
    argv = [dltest.exe(d2), "-headless", "-iwad", iwad, "-file", dltest.legacy_wad(d2), pwad, "-nosound",
            "-warp", str(number), "-maxtics", "3", "-mapinfodump", info]
    if dltest.run(argv, cwd=T, limit=60, env=dltest.environment(T)) != 0:
        print("map %d: run failed" % number)
        sys.exit(1)
    for line in expected:
        if not any(said.startswith(line) for said in dltest.lines(info)):
            print("map %d: missing '%s' in:" % (number, line))
            print(dltest.read(info))
            sys.exit(1)


check(11, "lumpname E1M1", "mapnumber 11", "namepic WILV01", "interpic WIMAP0",
      "exitnormal 12", "exitsecret 13", "episode 1 E1M2 |")
check(12, "exitnormal -1", "exitsecret -1")
check(13, "exitnormal 11", "exitsecret 11")
check(40, "lumpname MYLEVEL", "nicename The first map", "partime 77", "exitnormal 13", "exitsecret -1")
print("PASS")
