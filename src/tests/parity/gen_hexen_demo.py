#!/usr/bin/env python3
"""Write a PWAD holding one seeded random-input Hexen demo lump (XDEMO).

usage: gen_hexen_demo.py <out.wad> <map> <seed> <tics> [skill=3] [class=0] [players=1] [iwad]

With an IWAD the PWAD also holds a copy of the map with the three pieces of player 1's fourth weapon on their
start, so that the run builds the weapon and fires it. Without this no random walk ever gets there.

Hexen demo format: header skill, episode(1), map, then 8 x (in-game byte, class byte); one tic is 6 bytes
(forward, side, turn, buttons, look/fly, artifact); 0x80 ends the demo. The weapon is a button field, and Hexen
has four weapons, so the index is 0..3 (4..7 read outside weaponowned in vanilla).
"""
import random
import struct
import sys

# doomednums of the fighter's, cleric's and mage's weapon pieces
PIECES = ((12, 13, 16), (18, 19, 20), (21, 22, 23))
# a Hexen map is its marker and these lumps
MAP_LUMPS = 11


def wad_names(path):
    with open(path, 'rb') as f:
        _, count, diroff = struct.unpack('<4sii', f.read(12))
        f.seek(diroff)
        return [struct.unpack('<ii8s', f.read(16))[2].rstrip(b'\0').decode('latin1') for _ in range(count)]


def resolve_map(path, mp):
    """Hexen MAPINFO can name a warp number whose lump is another MAP## (warp 7 is MAP13).
    MAP07 itself is not in the IWAD. Return the lump number that exists."""
    names = wad_names(path)
    if ('MAP%02d' % mp) in names:
        return mp
    info = None
    with open(path, 'rb') as f:
        _, count, diroff = struct.unpack('<4sii', f.read(12))
        f.seek(diroff)
        for _ in range(count):
            pos, size, name = struct.unpack('<ii8s', f.read(16))
            if name.rstrip(b'\0') == b'MAPINFO':
                here = f.tell()
                f.seek(pos)
                info = f.read(size).decode('latin1', 'replace')
                f.seek(here)
                break
    if not info:
        return mp
    current = None
    warp_to = {}
    for raw in info.splitlines():
        line = raw.split(';', 1)[0].strip()
        if not line:
            continue
        parts = line.split()
        if parts[0].lower() == 'map' and len(parts) >= 2:
            try:
                current = int(parts[1])
            except ValueError:
                current = None
        elif parts[0].lower() == 'warptrans' and current is not None and len(parts) >= 2:
            try:
                warp_to[int(parts[1])] = current
            except ValueError:
                pass
    lump = warp_to.get(mp)
    if lump and ('MAP%02d' % lump) in names:
        return lump
    return mp


def map_with_pieces(path, mp, cls):
    with open(path, 'rb') as f:
        _, count, diroff = struct.unpack('<4sii', f.read(12))
        f.seek(diroff)
        entries = [struct.unpack('<ii8s', f.read(16)) for _ in range(count)]
        marker = ('MAP%02d' % mp).encode().ljust(8, b'\0')
        first = [name for _, _, name in entries].index(marker)
        lumps = []
        for pos, size, name in entries[first:first + 1 + MAP_LUMPS]:
            f.seek(pos)
            lumps.append((name, f.read(size)))
    name, things = lumps[1]
    assert name.rstrip(b'\0') == b'THINGS'
    # tid, x, y, height, angle, type, flags, special, args[5]
    fmt = '<7h6B'
    start = next(t for t in struct.iter_unpack(fmt, things) if t[5] == 1 and t[8] == 0)
    for piece in PIECES[cls]:
        # every skill, class and game mode
        things += struct.pack(fmt, 0, start[1], start[2], 0, 0, piece, 0x07e7, 0, 0, 0, 0, 0, 0)
    lumps[1] = (name, things)
    return lumps


def main():
    out, mp, seed, tics = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
    skill = int(sys.argv[5]) if len(sys.argv) > 5 else 3
    cls = int(sys.argv[6]) if len(sys.argv) > 6 else 0
    np_ = int(sys.argv[7]) if len(sys.argv) > 7 else 1
    iwad = sys.argv[8] if len(sys.argv) > 8 else None
    if iwad:
        mp = resolve_map(iwad, mp)
    write_demo(out, mp, seed, tics, skill, cls, np_, iwad)


def write_demo(out, mp, seed, tics, skill, cls, np_, iwad):
    r = random.Random(seed)
    b = bytearray([skill, 1, mp])
    for i in range(8):
        b += bytes([1 if i < np_ else 0, (cls + i) % 3])
    st = [[0, 0, 0, 0, 0, 0] for _ in range(np_)]
    for t in range(tics):
        for pl in range(np_):
            fwd, side, turn, btn, hold, _ = st[pl]
            if hold == 0:
                hold = r.randint(5, 40)
                fwd = r.choice([0, 25, 50, 50, 50, -25])
                side = r.choice([0, 0, 24, -24, 40, -40])
                turn = r.choice([0, 0, 0, 3, -3, 10, -10, 40, -40])
                btn = 0
                if r.random() < 0.5:
                    btn |= 1  # fire
                if r.random() < 0.08:
                    btn |= 2  # use
                if r.random() < 0.1:
                    btn |= 4 | (r.randint(0, 3) << 3)  # change weapon
            hold -= 1
            st[pl] = [fwd, side, turn, btn, hold, 0]
            b += struct.pack('<bbBBBB', fwd, side, turn & 0xff, btn & 0xff, 0, 0)
    b.append(0x80)
    lumps = map_with_pieces(iwad, mp, cls) if iwad else []
    lumps.append((b'XDEMO', bytes(b)))
    data = bytearray()
    directory = bytearray()
    for name, content in lumps:
        directory += struct.pack('<ii8s', 12 + len(data), len(content), name)
        data += content
    open(out, 'wb').write(b'PWAD' + struct.pack('<ii', len(lumps), 12 + len(data)) + data + directory)


if __name__ == '__main__':
    main()
