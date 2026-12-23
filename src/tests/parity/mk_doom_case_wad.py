#!/usr/bin/env python3
"""Build a small E1M1 PWAD for a Doom parity case.

usage: mk_doom_case_wad.py <DOOM1.WAD> <order|crush> <out.wad>

order: a zombieman is the first thing, then player starts 1-4 and four deathmatch starts.
crush: player 1 start, sector 38 tagged 99, linedef 49 is a W1 fast crusher (special 6).
The player starts just north of that line, so walking backward starts the crusher.
"""
import struct
import sys

iwad, kind, out = sys.argv[1], sys.argv[2], sys.argv[3]
d = open(iwad, "rb").read()
n, off = struct.unpack("<ii", d[4:12])
lumps = []
for i in range(n):
    p, s, nm = struct.unpack("<ii8s", d[off + 16 * i : off + 16 * i + 16])
    lumps.append((nm.rstrip(b"\0").decode(), d[p : p + s]))
names = [x[0] for x in lumps]
i = names.index("E1M1")
out_lumps = [("E1M1", b"")]
for k in range(1, 11):
    nm, data = lumps[i + k]
    if nm == "THINGS":
        if kind == "order":
            things = [
                (1120, -3616, 180, 3004, 7),
                (1056, -3616, 90, 1, 7),
                (1056, -3488, 90, 2, 7),
                (1200, -3600, 90, 3, 7),
                (1300, -3600, 90, 4, 7),
                (1100, -3500, 0, 11, 7),
                (1180, -3500, 0, 11, 7),
                (1260, -3500, 0, 11, 7),
                (1340, -3500, 0, 11, 7),
            ]
        elif kind == "crush":
            things = [(1056, -3616, 90, 1, 7)]
        else:
            raise SystemExit("kind must be order or crush")
        data = b"".join(struct.pack("<hhhhh", *t) for t in things)
    elif kind == "crush" and nm == "SECTORS":
        secs = [list(struct.unpack("<hh8s8shhh", data[26 * j : 26 * j + 26])) for j in range(len(data) // 26)]
        secs[38][6] = 99
        data = b"".join(struct.pack("<hh8s8shhh", *x) for x in secs)
    elif kind == "crush" and nm == "LINEDEFS":
        lds = [list(struct.unpack("<HHHHHHH", data[j * 14 : j * 14 + 14])) for j in range(len(data) // 14)]
        lds[49][3] = 6
        lds[49][4] = 99
        data = b"".join(struct.pack("<HHHHHHH", *x) for x in lds)
    out_lumps.append((nm, data))

body, dirs, pos = b"", [], 12
for nm, data in out_lumps:
    dirs.append((pos, len(data), nm))
    body += data
    pos += len(data)
dd = b"".join(struct.pack("<ii8s", p, s, nm.encode().ljust(8, b"\0")) for p, s, nm in dirs)
open(out, "wb").write(b"PWAD" + struct.pack("<ii", len(out_lumps), pos) + body + dd)
