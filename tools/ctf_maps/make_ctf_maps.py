#!/usr/bin/env python3
"""Makes the capture the flag and domination levels that come with the game.

  make_ctf_maps.py <folder for the lumps> [zdbsp]        needs the shapely module and zdbsp

Each level is drawn for the blue side, west of the middle.  Turned half around it is the red side, so
both sides have the same way to go.  Later shapes cover earlier ones; what no shape covers is solid.
All textures are in the shareware Doom, and so in every Doom and Doom II.
"""
import os
import struct
import subprocess
import sys
import tempfile

from shapely.geometry import LineString, Point, Polygon
from shapely.ops import unary_union

# what changes on the red side
RED = {"STARGR1": "STARTAN3", "STARG3": "STARTAN2", "DOORBLU": "DOORRED", "FLAT14": "FLOOR6_1", "FLOOR1_1": "FLOOR1_7",
       "CEIL4_3": "TLITE6_5", "FLAT20": "FLOOR4_1", "LITEBLU4": "DOORRED", "COMPSTA1": "PIPE2", "GRAY5": "BROWN1"}
BLUE_START, RED_START, BLUE_FLAG, RED_FLAG = 5080, 5081, 5130, 5131
# the posts of domination, A to E from the blue side to the red one
POST_A, POST_B, POST_C, POST_D, POST_E = 5140, 5141, 5142, 5143, 5144
SHOTGUN, CHAINGUN, ROCKETS, CLIP, SHELLS, ROCKET, BULLETS, SHELL_BOX = 2001, 2002, 2003, 2007, 2008, 2010, 2048, 2049
STIM, MEDIKIT, GREEN, BONUS, HELMET, BACKPACK, SOUL, LAMP, ROCKET_BOX = 2011, 2012, 2018, 2014, 2015, 8, 2013, 2028, 2046


def rect(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def cut(x0, y0, x1, y1, c):
    """a rectangle without its corners"""
    return [(x0 + c, y0), (x1 - c, y0), (x1, y0 + c), (x1, y1 - c), (x1 - c, y1), (x0 + c, y1), (x0, y1 - c), (x0, y0 + c)]


class Area:
    def __init__(self, shape, floor, ceil, light, flat, top, wall, riser):
        self.poly, self.floor, self.ceil, self.light = Polygon(shape), floor, ceil, light
        self.flat, self.top, self.wall, self.riser = flat, top, wall, riser
        self.special = 7 if flat.startswith("NUKAGE") else 0


class Level:
    def __init__(self):
        self.areas, self.things = [], []

    def add(self, shape, floor=0, ceil=192, light=176, flat="FLOOR4_8", top="CEIL3_5", wall="STONE2", riser=None, both=True):
        """solid when floor is None; both: also on the other side"""
        turns = ((1, {}), (-1, RED)) if both else ((1, {}),)
        for t, other in turns:
            points = [(x * t, y * t) for x, y in shape]
            self.areas.append(Area(points, floor, ceil, light, *(other.get(n, n) for n in (flat, top, wall, riser or wall))))

    def solid(self, shape, both=True):
        self.add(shape, None, both=both)

    def stairs(self, x0, y0, x1, y1, way, low, high, steps, **kw):
        """way: where it goes up, 'e' 'w' 'n' 's'"""
        for i in range(steps):
            a, b = i / steps, (i + 1) / steps
            if way in "ws":
                a, b = 1 - b, 1 - a
            x = (x0 + (x1 - x0) * a, x0 + (x1 - x0) * b) if way in "ew" else (x0, x1)
            y = (y0 + (y1 - y0) * a, y0 + (y1 - y0) * b) if way in "ns" else (y0, y1)
            self.add(rect(x[0], y[0], x[1], y[1]), low + (high - low) * (i + 1) // steps, **kw)

    def thing(self, kind, x, y, angle=0, both=True):
        self.things.append((x, y, angle, kind))
        if both:
            kind = {BLUE_START: RED_START, BLUE_FLAG: RED_FLAG, POST_A: POST_E, POST_B: POST_D}.get(kind, kind)
            self.things.append((-x, -y, (angle + 180) % 360, kind))

    def starts(self, places, views):
        """views: where the four players of any other game begin; the menu shows what the first one sees"""
        for x, y, angle in places:
            self.thing(BLUE_START, x, y, angle)
            self.thing(11, x, y, angle)
        for n, view in enumerate(views):
            self.things.append((*view, n + 1))

    def lumps(self):
        areas = self.areas

        def at(x, y):
            p = Point(x, y)
            for i in range(len(areas) - 1, -1, -1):
                if areas[i].poly.contains(p):
                    return i if areas[i].floor is not None else -1
            return -1

        edges = unary_union([LineString(list(a.poly.exterior.coords)) for a in areas])
        points, used, lines, sides = {}, {}, b"", b""
        for part in edges.geoms:
            for (ax, ay), (bx, by) in zip(part.coords, part.coords[1:]):
                a, b = (round(ax), round(ay)), (round(bx), round(by))
                assert max(abs(a[0] - ax), abs(a[1] - ay)) < 1e-6, "not on the grid: %s %s" % (ax, ay)
                length = ((b[0] - a[0]) ** 2 + (b[1] - a[1]) ** 2) ** .5
                nx, ny = (b[1] - a[1]) / length, (a[0] - b[0]) / length  # to the right
                mx, my = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
                right, left = at(mx + nx, my + ny), at(mx - nx, my - ny)
                if right == left:
                    continue
                if right < 0:
                    a, b, right, left = b, a, left, right
                ends = [points.setdefault(p, len(points)) for p in (a, b)]
                along = round((a[0] * (b[0] - a[0]) + a[1] * (b[1] - a[1])) / length) % 128
                numbers = []
                for me, other in ((right, left), (left, right)):
                    if me < 0:
                        numbers.append(-1)
                        continue
                    low = high = middle = "-"
                    if other < 0:
                        middle = areas[me].wall
                    else:
                        if areas[other].floor > areas[me].floor:
                            low = areas[other].riser
                        if areas[other].ceil < areas[me].ceil and "F_SKY1" != areas[other].top:
                            high = areas[me].wall
                    numbers.append(len(sides) // 30)
                    sides += struct.pack("<hh8s8s8sh", along if length > 32 else 0, 0, high.encode(), low.encode(), middle.encode(),
                                         used.setdefault(me, len(used)))
                lines += struct.pack("<7h", *ends, 1 if left < 0 else 4, 0, 0, *numbers)
        sectors = b"".join(struct.pack("<hh8s8shhh", areas[i].floor, areas[i].ceil, areas[i].flat.encode(), areas[i].top.encode(),
                                       areas[i].light, areas[i].special, 0) for i in used)
        for x, y, angle, kind in self.things:
            assert at(x, y) >= 0, "thing %d is in a wall: %d %d" % (kind, x, y)
        return [("THINGS", b"".join(struct.pack("<5h", *t, 7) for t in self.things)), ("LINEDEFS", lines), ("SIDEDEFS", sides),
                ("VERTEXES", b"".join(struct.pack("<hh", *p) for p in points)), ("SEGS", b""), ("SSECTORS", b""), ("NODES", b""),
                ("SECTORS", sectors), ("REJECT", b""), ("BLOCKMAP", b"")]


SKY = {"top": "F_SKY1", "light": 208}
TRIM = {"wall": "DOORBLU", "light": 192}


def crossfire():
    """small: one yard between two halls"""
    m = Level()
    base = {"wall": "STARGR1", "flat": "FLAT20", "top": "CEIL3_5"}
    step = {**base, "riser": "STEP4", "flat": "FLAT20"}
    # the yard in the middle
    m.add(cut(-672, -576, 672, 576, 128), 0, 320, flat="FLOOR7_1", wall="STONE2", both=False, **SKY)
    m.add(cut(-160, -160, 160, 160, 64), 16, 320, flat="FLOOR4_8", riser="STEP5", both=False, **SKY)
    m.add(cut(-96, -96, 96, 96, 32), 32, 320, flat="FLOOR5_1", riser="STEP5", both=False, **SKY)
    m.add(rect(-256, 416, 256, 576), 72, 320, flat="FLOOR0_6", riser="SUPPORT2", **SKY)
    m.stairs(-352, 416, -256, 576, "e", 0, 72, 4, ceil=320, flat="FLOOR0_6", riser="SUPPORT2", **SKY)
    m.stairs(256, 416, 352, 576, "w", 0, 72, 4, ceil=320, flat="FLOOR0_6", riser="SUPPORT2", **SKY)
    m.add(rect(-448, -64, -384, 64), 56, 320, flat="FLOOR4_8", riser="METAL1", **SKY)
    m.add(rect(-320, 224, -256, 288), 56, 320, flat="FLOOR4_8", riser="METAL1", **SKY)
    m.add(rect(-320, -288, -256, -224), 56, 320, flat="FLOOR4_8", riser="METAL1", **SKY)
    # the hall
    m.add(cut(-1120, -320, -704, 320, 32), 0, 192, **base)
    m.add(rect(-704, 160, -672, 288), 0, 128, flat="FLAT20", **TRIM)
    m.add(rect(-704, -288, -672, -160), 0, 128, flat="FLAT20", **TRIM)
    m.add(rect(-704, -64, -672, 64), 40, 112, flat="FLAT20", riser="STARGR1", **TRIM)
    m.solid(rect(-928, 144, -880, 192))
    m.solid(rect(-928, -192, -880, -144))
    m.stairs(-1120, -96, -1024, 96, "w", 0, 64, 4, ceil=192, **step)
    # the flag
    m.add(cut(-1600, -256, -1152, 256, 64), 64, 256, 192, "FLAT14", "CEIL4_3", "STARGR1")
    m.add(rect(-1152, -64, -1120, 64), 64, 176, flat="FLAT20", **TRIM)
    m.add(cut(-1536, -64, -1408, 64, 32), 80, 240, 240, "FLOOR1_1", "FLOOR1_1", "STARGR1", "STEP4")
    # around the south
    m.add(rect(-1392, -288, -1264, -256), 64, 176, flat="FLAT20", **TRIM)
    m.add(rect(-1408, -448, -1248, -288), 64, 192, 144, **base)
    m.add(rect(-1248, -448, -704, -336), 0, 160, 144, **base)
    m.stairs(-1248, -448, -1152, -336, "w", 0, 64, 4, ceil=192, light=144, **step)
    m.add(rect(-704, -448, -672, -336), 0, 128, flat="FLAT20", **TRIM)

    m.thing(BLUE_FLAG, -1472, 0)
    m.thing(POST_A, -864, 0)
    m.thing(POST_B, 0, 496)
    m.thing(POST_C, 0, 0, both=False)
    m.starts([(-1088, 224, 0), (-1088, -224, 0), (-992, 256, 0), (-992, -256, 0),
              (-1216, 160, 180), (-1216, -160, 180), (-1536, 160, 0), (-1536, -160, 0)],
             [(-64, -552, 80), (64, -552, 100), (-192, -552, 60), (192, -552, 120)])
    m.thing(ROCKETS, 0, 0, both=False)
    m.thing(CHAINGUN, 0, 496)
    m.thing(SHOTGUN, -800, 0)
    m.thing(SHELLS, -800, 48)
    m.thing(SHELLS, -800, -48)
    for x, y in ((-160, 496), (160, 496)):
        m.thing(BULLETS, x, y)
    m.thing(ROCKET, -480, 288)
    m.thing(ROCKET, -480, -288)
    m.thing(GREEN, -960, -392)
    m.thing(MEDIKIT, -1328, -400)
    m.thing(MEDIKIT, -288, 0)
    m.thing(STIM, -752, 288)
    m.thing(STIM, -752, -288)
    for x in (-864, -800, -736):
        m.thing(BONUS, x, -392)
    m.thing(LAMP, -1232, 208)
    m.thing(LAMP, -1232, -208)
    return m


def poison():
    """medium: a canal of nukage that anyone can wade through, for a price"""
    m = Level()
    base = {"wall": "GRAY5", "flat": "FLAT20", "top": "CEIL3_5"}
    step = {**base, "riser": "STEP4"}
    yard = {"flat": "FLOOR7_1", "wall": "STONE3", **SKY}
    m.add(cut(-1024, -896, 1024, 896, 192), 0, 384, both=False, **yard)
    m.add(rect(-192, -896, 192, 896), -24, 384, flat="NUKAGE1", riser="NUKE24", wall="STONE3", both=False, **SKY)
    m.add(rect(-192, -80, 192, 80), 0, 384, flat="FLOOR5_1", riser="NUKE24", both=False, **SKY)
    m.add(rect(-192, 560, 192, 688), 0, 384, flat="FLOOR5_1", riser="NUKE24", **SKY)
    m.add(rect(-32, -240, 32, -176), 40, 384, flat="FLOOR4_8", riser="METAL1", **SKY)
    # a tower with a view, and cover on the way
    m.add(rect(-640, 256, -448, 448), 96, 384, flat="FLOOR4_8", riser="STONE2", **SKY)
    m.stairs(-640, 448, -448, 592, "s", 0, 96, 6, ceil=384, flat="FLOOR4_8", riser="STEP5", **SKY)
    m.solid(rect(-640, -384, -512, -192))
    m.add(rect(-512, -384, -448, -320), 48, 384, flat="FLOOR4_8", riser="METAL1", **SKY)
    m.add(rect(-384, -32, -320, 32), 48, 384, flat="FLOOR4_8", riser="METAL1", **SKY)
    m.solid(cut(-416, -672, -320, -576, 24))
    # the hall behind the gate
    m.add(rect(-1056, -96, -1024, 96), 0, 160, flat="FLAT20", **TRIM)
    m.add(cut(-1472, -288, -1056, 288, 64), 0, 256, **base)
    m.add(rect(-1296, -64, -1232, 64), 24, 256, flat="FLOOR0_3", riser="COMPSTA1", top="CEIL3_5", wall="GRAY5")
    # up to the flag on both sides of a balcony
    m.add(rect(-1664, -96, -1472, 96), 96, 256, **{**base, "flat": "FLAT14"})
    for y in (128, -224):
        m.stairs(-1664, y, -1472, y + 96, "w", 0, 96, 8, ceil=224, **step)
    m.add(cut(-2176, -320, -1664, 320, 96), 96, 288, 192, "FLAT14", "CEIL4_3", "GRAY5")
    m.add(cut(-2080, -80, -1920, 80, 40), 112, 272, 240, "FLOOR1_1", "FLOOR1_1", "GRAY5", "STEP4")
    # the long way around in the south
    m.add(rect(-1056, -640, -1024, -512), 0, 128, flat="FLAT20", **TRIM)
    m.add(rect(-1472, -656, -1056, -496), 0, 160, 144, **base)
    m.stairs(-1664, -656, -1472, -496, "w", 0, 96, 8, ceil=256, light=144, **step)
    m.add(rect(-1984, -656, -1664, -496), 96, 256, 144, **base)
    m.add(rect(-1984, -496, -1856, -352), 96, 256, 144, **base)
    m.add(rect(-1984, -352, -1856, -320), 96, 224, flat="FLAT20", **TRIM)

    m.thing(BLUE_FLAG, -2000, 0)
    m.thing(POST_A, -1152, 0)
    m.thing(POST_B, 0, 624)
    m.thing(POST_C, 0, 0, both=False)
    m.starts([(-1408, 192, 0), (-1408, -192, 0), (-1120, 240, 180), (-1120, -240, 180), (-1744, 256, 180), (-1744, -256, 180),
              (-2112, 128, 0), (-2112, -128, 0), (-1184, -240, 90), (-1184, 240, 270)],
             [(-480, 288, 325), (-608, 288, 325), (-480, 416, 325), (-544, 416, 325)])
    m.thing(ROCKETS, 0, 0, both=False)
    m.thing(SOUL, 0, -208)
    m.thing(CHAINGUN, -544, 352)
    m.thing(BULLETS, -608, 416)
    m.thing(SHOTGUN, -1264, 0)
    m.thing(SHELLS, -1264, 128)
    m.thing(SHELLS, -1264, -128)
    m.thing(SHOTGUN, -768, -576)
    m.thing(SHELL_BOX, -256, 624)
    m.thing(ROCKET, -256, 128)
    m.thing(ROCKET, -256, -128)
    m.thing(ROCKET, -480, -240)
    m.thing(GREEN, -1920, -576)
    m.thing(MEDIKIT, -1568, 0)
    m.thing(MEDIKIT, -704, 0)
    m.thing(MEDIKIT, -1248, -576)
    m.thing(STIM, -896, 480)
    m.thing(STIM, -896, -480)
    for y in (-448, -512, -576):
        m.thing(BONUS, -256, y)
    m.thing(LAMP, -1696, 144)
    m.thing(LAMP, -1696, -144)
    m.thing(CLIP, -1360, 0)
    return m


def hill():
    """large: three ways, a hill in the middle one"""
    m = Level()
    base = {"wall": "STARG3", "flat": "FLOOR0_3", "top": "CEIL3_5"}
    step = {**base, "riser": "STEP4"}
    out = {"flat": "FLOOR7_2", "wall": "BROWNHUG", **SKY}
    # the field
    m.add(cut(-1152, -448, 1152, 448, 128), 0, 448, both=False, **out)
    for i, r in enumerate((384, 288, 192)):
        m.add(cut(-r, -r, r, r, r // 3 // 16 * 16), 24 * (i + 1), 448, flat="FLOOR7_2" if i < 2 else "FLOOR4_8", riser="BROWNHUG",
              wall="BROWNHUG", both=False, **SKY)
    m.solid(cut(-800, 128, -672, 256, 32))
    m.solid(cut(-736, -256, -608, -128, 32))
    m.add(rect(-544, 192, -480, 256), 48, 448, flat="FLOOR4_8", riser="METAL1", **SKY)
    # the courtyard, with a post on each side of the gate
    m.add(cut(-1856, -448, -1216, 448, 64), 0, 384, flat="FLOOR4_8", wall="STARG3", **SKY)
    m.add(rect(-1216, -112, -1152, 112), 0, 192, flat="FLOOR0_3", **TRIM)
    for y0, y1, way in ((192, 320, "n"), (-320, -192, "s")):
        a, b = (y1, 448) if way == "n" else (-448, y0)
        m.add(rect(-1408, a, -1216, b), 80, 384, flat="FLOOR0_3", riser="STARG3", wall="STARG3", **SKY)
        m.stairs(-1408, y0, -1280, y1, way, 0, 80, 4, ceil=384, flat="FLOOR0_3", riser="STEP4", wall="STARG3", **SKY)
    for y in (384, -416):  # they look out over the field
        m.add(rect(-1216, y - 32 if y > 0 else y, -1152, y + 32 if y > 0 else y + 64), 112, 256, flat="FLOOR0_3", riser="STARG3", **TRIM)
    m.solid(cut(-1632, -32, -1568, 32, 16))
    # the flag
    m.add(cut(-2560, -320, -1920, 320, 160), 0, 256, 192, "FLAT14", "CEIL4_3", "STARG3")
    m.add(rect(-1920, -80, -1856, 80), 0, 160, flat="FLOOR0_3", **TRIM)
    m.add(cut(-2352, -112, -2128, 112, 48), 16, 240, 208, "FLAT14", "CEIL4_3", "STARG3", "STEP4")
    m.add(cut(-2304, -64, -2176, 64, 32), 32, 224, 240, "FLOOR1_1", "FLOOR1_1", "STARG3", "STEP4")
    # a covered way on each side, from the flag to the other base
    for s in (1, -1):
        def box(x0, y0, x1, y1):
            return rect(x0, min(y0 * s, y1 * s), x1, max(y0 * s, y1 * s))
        m.add(box(-2304, 320, -2176, 352), 0, 144, flat="FLOOR0_3", **TRIM)
        m.add(box(-2304, 352, -2176, 704), 0, 160, 144, **base)
        m.add(box(-2176, 560, -320, 704), 0, 160, 144, **base)
        m.add(box(-1600, 448, -1472, 560), 0, 144, flat="FLOOR0_3", **TRIM)
        for x in (-2048, -1280, -832):  # lamps
            m.add(box(x, 560, x + 64, 704), 0, 152, 208, "FLOOR0_3", "TLITE6_1", "STARG3")
        m.add(box(-1088, 704, -960, 768), 0, 136, 128, **base)
        m.add(box(-384, 560, -320, 704), 0, 144, flat="FLOOR0_3", **TRIM)
    m.add(cut(-320, 512, 320, 832, 64), 0, 224, 176, "FLOOR5_1", "CEIL5_1", "STONE2")
    m.add(rect(-320, 560, -256, 704), 0, 224, 176, "FLOOR5_1", "CEIL5_1", "STONE2")
    m.add(rect(256, 560, 320, 704), 0, 224, 176, "FLOOR5_1", "CEIL5_1", "STONE2")
    m.add(rect(-96, 448, 96, 512), 0, 144, flat="FLOOR5_1", wall="DOORSTOP", light=192)
    m.add(cut(-64, 640, 64, 768, 32), 24, 200, 224, "FLOOR4_8", "TLITE6_1", "STONE2", "STEP5")

    m.thing(BLUE_FLAG, -2240, 0)
    m.thing(POST_A, -1440, 0)
    m.thing(POST_B, 0, 672)
    m.thing(POST_C, 0, 0, both=False)
    m.starts([(-1792, 256, 0), (-1792, -256, 0), (-1696, 320, 0), (-1696, -320, 0), (-1984, 192, 180), (-1984, -192, 180),
              (-2480, 96, 0), (-2480, -96, 0), (-1696, 160, 0), (-1696, -160, 0), (-1984, 128, 180), (-1984, -128, 180)],
             [(-1040, 0, 0), (-1040, 80, 0), (-1040, -80, 0), (-1040, 160, 0)])
    m.thing(ROCKETS, -112, 0)
    m.thing(SOUL, 0, 112, both=False)
    m.thing(HELMET, 0, -112, both=False)
    m.thing(ROCKET_BOX, -240, 0)
    m.thing(BACKPACK, 0, 704)
    m.thing(CHAINGUN, -160, 640)
    m.thing(BULLETS, 160, 640)
    m.thing(CHAINGUN, -1312, 384)
    m.thing(SHOTGUN, -1520, 0)
    m.thing(SHELLS, -1520, 64)
    m.thing(SHELLS, -1520, -64)
    m.thing(SHELL_BOX, -1312, -384)
    m.thing(GREEN, -1024, 736)
    m.thing(GREEN, -1024, -736)
    m.thing(MEDIKIT, -960, 0)
    m.thing(MEDIKIT, -2240, 560)
    m.thing(MEDIKIT, -2240, -560)
    m.thing(MEDIKIT, -448, 632)
    m.thing(MEDIKIT, -448, -632)
    m.thing(STIM, -1088, 256)
    m.thing(STIM, -1088, -256)
    m.thing(ROCKET, -640, 0)
    m.thing(ROCKET, -576, -320)
    for x in (-704, -640, -576):
        m.thing(BONUS, x, 632)
        m.thing(BONUS, x, -632)
    m.thing(LAMP, -1824, 128)
    m.thing(LAMP, -1824, -128)
    return m


def main():
    out, zdbsp = sys.argv[1], (sys.argv[2:] or ["zdbsp"])[0]
    for number, make in enumerate((crossfire, poison, hill), 1):
        lumps = [("MAP01", b"")] + make().lumps()
        with tempfile.TemporaryDirectory() as work:
            plain, built = os.path.join(work, "plain.wad"), os.path.join(work, "built.wad")
            body, table = b"", b""
            for name, data in lumps:
                table += struct.pack("<ii8s", 12 + len(body), len(data), name.encode())
                body += data
            with open(plain, "wb") as f:
                f.write(b"PWAD" + struct.pack("<ii", len(lumps), 12 + len(body)) + body + table)
            subprocess.run([zdbsp, "-R", "-o", built, plain], check=True, stdout=subprocess.DEVNULL)
            with open(built, "rb") as f:
                wad = f.read()
        count, at = struct.unpack("<ii", wad[4:12])
        for i in range(1, count):
            where, size, name = struct.unpack("<ii8s", wad[at + 16 * i:at + 16 * i + 16])
            with open(os.path.join(out, "CTF%d_%s.lmp" % (number, name.rstrip(b"\0").decode())), "wb") as f:
                f.write(wad[where:where + size])
            print("CTF%d %-8s %6d" % (number, name.rstrip(b"\0").decode(), size))


if __name__ == "__main__":
    main()
