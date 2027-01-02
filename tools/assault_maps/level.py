"""Levels with floors above floors: 3D floors, water, colored light, railings, things at any height.

Later shapes cover earlier ones; what no shape covers is solid.  Written in the format of Hexen's levels, as only that one
holds the height of a thing.  A control sector in a row below the level stands for each floor in the air.
"""

import math
import struct

import numpy as np
import shapely
from shapely.geometry import LineString, Point, Polygon

SOLID, CLEAR, WATER, MURK, FOG, LIGHT = 281, 300, 301, 304, 302, 303
POND, LAKE, RIVER, FALL = 1, 2, 3, 4  # src/include/p_flow.h
SKY = {"top": "F_SKY1", "light": 208}
# the marks of assault; 0 added for the first goal, and of a gate that can be walked over this much stays when it is open
GOAL, GATE, DEFENDERS, BEAM = 5150, 5160, 5170, 24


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
        self.door = None  # the picture on a ceiling that comes down


def run_on(faces):
    """Where the picture starts on each face (number, picture, start, end), so that it runs on round a bend"""
    begin = {}
    for n, shown, a, b in faces:
        begin.setdefault((shown, a), []).append((n, a, b))
    way = {n: ((b[0] - a[0]) / math.dist(a, b), (b[1] - a[1]) / math.dist(a, b)) for n, _, a, b in faces}
    after, before = {}, {}
    for n, shown, a, b in faces:
        bends = [(way[n][0] * way[k][0] + way[n][1] * way[k][1], k) for k, _, _ in begin.get((shown, b), []) if k not in before]
        # a sharper corner starts anew, on the grid, as crates need it
        if bends and max(bends)[0] > 0.6:
            after[n] = max(bends)[1]
            before[after[n]] = n
    size = {n: math.dist(a, b) for n, _, a, b in faces}
    first = {n: a[0] * way[n][0] + a[1] * way[n][1] for n, _, a, b in faces}
    x = {}
    # the ends of a run first, and then what is left: the rings
    for n in [n for n in first if n not in before] + list(first):
        at = first[n]
        while n is not None and n not in x:
            x[n] = at
            at += size[n]
            n = after.get(n)
    return x


def stair_rail(tex, rise, up):
    """the name of a railing's picture for steps so long and so high"""
    return "%s%02d%s" % ({"DLRAIL": "DLS", "DLRAIL2": "DLT"}[tex], rise[0], "U" if up else "D")


class Bend:
    """Bends what was drawn straight along x (or y): `way` says how far to the side it goes, by the part of its length."""

    def __init__(self, x0, x1, y, way, near, far, turned=False):
        self.x0, self.x1, self.y, self.way, self.near, self.far, self.turned = x0, x1, y, way, near, far, turned

    def moves(self, p):
        x, y = p[::-1] if self.turned else p
        t, d = (x - self.x0) / (self.x1 - self.x0), y - self.y
        if not 0 < t < 1 or abs(d) >= self.far:
            return 0, 0
        # all of it near the line, and less and less beside it
        part = 1 if abs(d) <= self.near else 0.5 + 0.5 * math.cos(math.pi * (abs(d) - self.near) / (self.far - self.near))
        a = math.atan2(self.way(t + 1e-4) - self.way(t - 1e-4), 2e-4 * (self.x1 - self.x0))
        m = -d * math.sin(a) * part, (self.way(t) + d * (math.cos(a) - 1)) * part
        return m[::-1] if self.turned else m


def bow(size):
    """out to one side and back"""
    return lambda t: size * (0.5 - 0.5 * math.cos(2 * math.pi * t)) if 0 < t < 1 else 0


def snake(size):
    """to one side, to the other and back"""
    return lambda t: size * math.sin(2 * math.pi * t) * math.sin(math.pi * t) if 0 < t < 1 else 0


class Level:
    def __init__(self):
        self.areas, self.decks, self.tints, self.rails, self.deco = [], [], [], [], []
        self.bends = []

    def bent(self, x, y):
        """where a place of the drawing is in the level"""
        m = [b.moves((x, y)) for b in self.bends]
        return x + sum(a for a, _ in m), y + sum(b for _, b in m)

    def pieces(self, a, b):
        """a wall, in parts that are short enough to follow the bends"""
        mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        p, q, c = self.bent(*a), self.bent(*b), self.bent(*mid)
        if math.dist(a, b) < 48 or math.dist(a, b) < 200 and math.dist(c, ((p[0] + q[0]) / 2, (p[1] + q[1]) / 2)) < 1.5:
            return [(a, b)]
        return self.pieces(a, mid) + self.pieces(mid, b)

    def add(self, shape, floor=0, ceil=192, light=176, flat="FLOOR4_8", top="CEIL3_5", wall="STONE2", riser=None):
        """solid when floor is None"""
        points = list(shape.exterior.coords) if hasattr(shape, "area") else shape
        self.areas.append(Area(points, floor, ceil, light, flat, top, wall, riser or wall))

    def solid(self, shape):
        self.add(shape, None)

    def lay(self, kind, *places, a=0):
        """things on a floor: (x, y), or (x, y, how high that floor is)"""
        for x, y, *z in places:
            floors = [f for f, room in self.levels(x, y) if room >= 56]
            assert floors, "thing %d is in a wall: %d %d" % (kind, x, y)
            floor = min(floors, key=lambda f: abs(f - z[0])) if z else floors[0]
            self.put(kind, x, y, floor - self.under(x, y).floor, a)

    def stairs(self, x0, y0, x1, y1, way, low, high, steps, **kw):
        """way: where it goes up, 'e' 'w' 'n' 's'"""
        for i in range(steps):
            a, b = i / steps, (i + 1) / steps
            if way in "ws":
                a, b = 1 - b, 1 - a
            x = (x0 + (x1 - x0) * a, x0 + (x1 - x0) * b) if way in "ew" else (x0, x1)
            y = (y0 + (y1 - y0) * a, y0 + (y1 - y0) * b) if way in "ns" else (y0, y1)
            self.add(rect(x[0], y[0], x[1], y[1]), low + (high - low) * (i + 1) // steps, **kw)

    def path(self, pts, w, floor=0, ceil=144, **k):
        """a corridor along straight lines"""
        h = w // 2
        for (ax, ay), (bx, by) in zip(pts, pts[1:]):
            self.add(rect(min(ax, bx) - h, min(ay, by) - h, max(ax, bx) + h, max(ay, by) + h), floor, ceil, **k)

    def lamps(self, pts, w, floor, ceil, flat, wall, every=1100):
        for (ax, ay), (bx, by) in zip(pts, pts[1:]):
            L = math.dist((ax, ay), (bx, by))
            for i in range(1, int(L // every) + 1):
                x, y = round(ax + (bx - ax) * i * every / L), round(ay + (by - ay) * i * every / L)
                if abs(i * every - L) > 200:
                    self.add(
                        rect(x - 32, y - w // 2, x + 32, y + w // 2) if ay == by else rect(x - w // 2, y - 32, x + w // 2, y + 32),
                        floor,
                        ceil,
                        216,
                        flat,
                        "TLITE6_1",
                        wall,
                    )

    def gate(self, x0, y0, x1, y1, floor=0, ceil=192):
        self.add(rect(x0, y0, x1, y1), floor, ceil, 192, "FLOOR5_1", "CEIL5_1", "DOORBLU")

    def shut(self, x0, y0, x1, y1, floor=0):
        """a gate on the attackers' start: shut until the attack begins; the door is in the middle, across the way"""
        self.add(rect(x0, y0, x1, y1), floor, floor + 128, 192, "FLOOR5_1", "CEIL5_1", "STONE2")
        d = (
            ((x0 + x1) // 2 - 16, y0, (x0 + x1) // 2 + 16, y1)
            if y1 - y0 > x1 - x0 or y1 - y0 == 256
            else (x0, (y0 + y1) // 2 - 16, x1, (y0 + y1) // 2 + 16)
        )
        g = (d[0] - 8, d[1], d[2] + 8, d[3]) if d[2] - d[0] == 32 else (d[0], d[1] - 8, d[2], d[3] + 8)
        self.add(rect(*g), floor, floor + 128, 192, "FLOOR5_1", "CEIL5_1", "STONE2")
        self.add(rect(*d), floor, floor + 128, 192, "FLOOR5_1", "CEIL5_1", "DOORTRAK")
        self.areas[-1].door = "BIGDOOR2"
        self.put(GATE, (d[0] + d[2]) // 2, (d[1] + d[3]) // 2)

    def under(self, x, y):
        for a in reversed(self.areas):
            if a.poly.contains(Point(x, y)):
                return a

    def deck(self, shape, bot, top, flat="DLGRATE", under=None, side="DLGIRD", light=None, kind=SOLID, alpha=None, like=0):
        """a floor in the air.  Under it the light is `light`"""
        p = Polygon(shape) if not hasattr(shape, "area") else shape
        self.decks.append(
            dict(poly=p, bot=bot, top=top, flat=flat, under=under or flat, side=side, light=light, kind=kind, alpha=alpha, like=like)
        )
        return self.decks[-1]

    def water(self, shape, top, bot, flat="DLWATER", alpha=150, light=176, murk=False, like=0, to=0):
        """like: POND, LAKE or RIVER, which flows, or has its wind, to `to` degrees"""
        like += round(to / 22.5) % 16 * 16
        return self.deck(shape, bot, top, flat, side=flat, light=light, kind=MURK if murk else WATER, alpha=alpha, like=like)

    def tint(self, shape, color):
        self.tints.append((Polygon(shape) if not hasattr(shape, "area") else shape, color))

    def rail(self, pts, z, tex="DLRAIL", h=40, block=False, rise=None):
        """h: how high it stops people; rise: (how long a step is, how high), for one that goes up from the first point to the second"""
        self.rails.append(dict(line=LineString(pts), z=z, tex=tex, h=h, block=block, rise=rise))

    def barrier(self, goal, *pts):
        """stands there for a while after that goal (1...) has fallen, for the attackers only"""
        x, y = ((pts[0][k] + pts[-1][k]) / 2 for k in (0, 1))
        self.rails.append(dict(line=LineString(pts), z=self.under(x + 1, y + 1).floor, tex="-", h=0, block=False, rise=None, barrier=goal))

    def decal(self, x0, y0, x1, y1, z, tex, h=128):
        self.rails.append(dict(line=LineString([(x0, y0), (x1, y1)]), z=z, tex=tex, h=h, block=False, decal=True))

    def put(self, kind, x, y, z=0, a=0, args=(0, 0)):
        self.deco.append((round(x), round(y), round(z), a, kind, args))

    def bridge(self, a, b, w, z, thick=16, rail="DLRAIL", flat="DLGRATE", side="DLGIRD", light=None, truss=False, ends=0):
        """straight from a to b, any direction"""
        L = math.dist(a, b)
        ux, uy = (b[0] - a[0]) / L, (b[1] - a[1]) / L
        nx, ny = -uy * w / 2, ux * w / 2
        c = [(round(p[0] + s * nx), round(p[1] + s * ny)) for p, s in ((a, 1), (b, 1), (b, -1), (a, -1))]
        d = self.deck(c, z - thick, z, flat, side=side, light=light)
        for p, q in ((c[0], c[1]), (c[3], c[2])):
            e = lambda P, Q, t: (round(P[0] + (Q[0] - P[0]) * t / L), round(P[1] + (Q[1] - P[1]) * t / L))
            if rail:
                self.rail(
                    [e(p, q, ends), e(q, p, ends)],
                    z - 80 if truss else z,
                    {"DLRAIL": "DLBRID", "DLRAIL2": "DLBRID2"}[rail] if truss else rail,
                    h=120 if truss else 40,
                )
        return d

    def steps(self, x0, y0, x1, y1, way, low, high, n, thick=12, flat="DLGRATE", side="DLGIRD", rail=None):
        """open stairs in the air, up towards `way`; the railing runs through the edges of the steps"""
        rise = (round(math.dist((x0,), (x1,)) / n if way in "ew" else math.dist((y0,), (y1,)) / n), round((high - low) / n))
        for i in range(n):
            a, b = i / n, (i + 1) / n
            if way in "ws":
                a, b = 1 - b, 1 - a
            x = (round(x0 + (x1 - x0) * a), round(x0 + (x1 - x0) * b)) if way in "ew" else (x0, x1)
            y = (round(y0 + (y1 - y0) * a), round(y0 + (y1 - y0) * b)) if way in "ns" else (y0, y1)
            z = low + round((high - low) * (i + 1) / n)
            self.deck(rect(x[0], y[0], x[1], y[1]), z - thick, z, flat, side=side)
            if rail:
                for l in (
                    (((x[0], y[0]), (x[1], y[0])), ((x[0], y[1]), (x[1], y[1])))
                    if way in "ew"
                    else (((x[0], y[0]), (x[0], y[1])), ((x[1], y[0]), (x[1], y[1])))
                ):
                    self.rail(l if way in "en" else l[::-1], z - rise[1], rail, rise=rise)

    def rough(self, shapes, amp=46, step=230, seed=1, keep=()):
        """one outline around the shapes, with walls as uneven as rock; near `keep` they stay straight"""
        g = shapely.unary_union([Polygon(s) if not hasattr(s, "area") else s for s in shapes])
        rnd = np.random.default_rng(seed)
        out = []
        c = list((g.exterior if g.geom_type == "Polygon" else max(g.geoms, key=lambda q: q.area).exterior).coords)
        for a, b in zip(c, c[1:]):
            n = max(1, round(math.dist(a, b) / step))
            ux, uy = (b[0] - a[0]) / math.dist(a, b), (b[1] - a[1]) / math.dist(a, b)
            for i in range(n):
                x, y = a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n
                if all(math.dist((x, y), k[:2]) > k[2] for k in keep):
                    d = rnd.uniform(-amp, amp)
                    t = rnd.uniform(-0.25, 0.25) * step if i else 0
                    x += -uy * d + ux * t
                    y += ux * d + uy * t
                out.append((round(x), round(y)))
        p = Polygon(out)
        return p if p.is_valid else max(getattr(p.buffer(0), "geoms", [p.buffer(0)]), key=lambda q: q.area)

    def rim(self, shape, levels, tex, flat="FLOOR7_1", light=200, seed=1):
        """hills around an open place instead of walls up to the sky: (how far out, how high) from the inside"""
        p = Polygon(shape) if not hasattr(shape, "area") else shape
        new = []
        n = len(self.areas)
        for i, (w, z) in enumerate(levels):
            self.add(
                self.rough([p.buffer(w, join_style=2).simplify(30)], min(w * 0.22, 60), 260, seed + i),
                z,
                z + 8,
                light,
                flat,
                "F_SKY1",
                tex,
                tex,
            )
        new = self.areas[n:]
        del self.areas[n:]
        self.areas[:0] = new[::-1]

    def boulders(self, *at, floor=0, ceil=1200, tex="DLCLIFF", flat="FLOOR7_1", seed=3):
        rnd = np.random.default_rng(seed)
        for x, y, r in at:
            for k, h in ((1, 0.45), (0.62, 0.85)):
                n = 7
                t = rnd.random() * 6
                self.add(
                    [
                        (
                            round(x + r * k * rnd.uniform(0.8, 1.1) * math.cos(t + i * 2 * math.pi / n)),
                            round(y + r * k * rnd.uniform(0.8, 1.1) * math.sin(t + i * 2 * math.pi / n)),
                        )
                        for i in range(n)
                    ],
                    floor + round(r * h),
                    ceil,
                    208,
                    flat,
                    "F_SKY1",
                    tex,
                    tex,
                )

    def crate(self, x, y, n=1, floor=0, size=64, kind=0, ceil=None, top=None, light=None):
        """Doom's crates on the grid of 64, so that their pictures fit"""
        x, y = round(x / 64) * 64, round(y / 64) * 64
        a = self.under(x + 32, y + 32)
        self.add(
            rect(x, y, x + size, y + size),
            floor + 64 * n,
            a.ceil,
            a.light,
            ("CRATOP1", "CRATOP2")[kind],
            a.top,
            a.wall,
            "CRATWIDE" if size == 128 else ("CRATE1", "CRATE2")[kind],
        )

    def stack(self, x, y, seed=0, floor=0):
        r = np.random.default_rng(seed + 900)
        self.crate(x, y, 2, floor, 128, int(r.integers(2)))
        for dx, dy in ((128, 0), (0, -64), (-64, 64)):
            if r.random() < 0.75:
                self.crate(x + dx, y + dy, 1, floor, 64, int(r.integers(2)))

    def octa(self, x, y, r):
        k = round(r * 0.414)
        return [
            (x - k, y - r),
            (x + k, y - r),
            (x + r, y - k),
            (x + r, y + k),
            (x + k, y + r),
            (x - k, y + r),
            (x - r, y + k),
            (x - r, y - k),
        ]

    def ringrail(self, pts, z, tex="DLRAIL", skip=()):
        for i, (a, b) in enumerate(zip(pts, pts[1:] + pts[:1])):
            if i not in skip:
                self.rail([a, b], z, tex)

    # where one can stand at a point, as (height, room above)
    def levels(self, x, y):
        a = self.under(x, y)
        if a is None or a.floor is None:
            return []
        p = shapely.Point(x, y)
        solid = sorted((d["bot"], d["top"]) for d in self.decks if d["kind"] in (SOLID, CLEAR) and d["poly"].contains(p))
        out, z = [], a.floor
        for b, t in solid + [(a.ceil, a.ceil)]:
            if b - z > 0:
                out.append((z, b - z))
            z = max(z, t)
        return out

    def lumps(self):
        A = self.areas
        polys = np.array([a.poly for a in A])
        dp = np.array([d["poly"] for d in self.decks])
        tp = np.array([t[0] for t in self.tints])
        edges = shapely.unary_union(
            [p.exterior for p in [a.poly for a in A] + [d["poly"] for d in self.decks] + [t[0] for t in self.tints]]
            + [r["line"] for r in self.rails],
            grid_size=1,
        )
        edges = shapely.unary_union(edges, grid_size=1)
        S = []
        for g in getattr(edges, "geoms", [edges]):
            c = [(round(x), round(y)) for x, y in g.coords]
            S += [(a, b) for a, b in zip(c, c[1:]) if a != b]
        S = sorted({tuple(sorted(s)) for s in S})  # so that the same level gives the same lumps
        if self.bends:
            S = [piece for s in S for piece in self.pieces(*s)]
        P = np.array(S, float)
        mid = P.mean(1)
        d = P[:, 1] - P[:, 0]
        L = np.hypot(*d.T)
        n = np.stack([d[:, 1], -d[:, 0]], 1) / L[:, None]
        pts = np.concatenate([mid + n * 0.6, mid - n * 0.6])
        N = len(pts)
        G = shapely.points(pts)
        area = np.full(N, -1)
        tree = shapely.STRtree(G)
        i, j = tree.query(polys, predicate="contains")
        np.maximum.at(area, j, i)
        area = np.array([-1 if k < 0 or A[k].floor is None else k for k in area])
        held = [[] for _ in range(N)]
        tint = [None] * N
        if len(dp):
            for a, b in zip(*tree.query(dp, predicate="contains")):
                if area[b] >= 0 and self.decks[a]["top"] > A[area[b]].floor and self.decks[a]["bot"] < A[area[b]].ceil:
                    held[b].append(int(a))
        if len(tp):
            for a, b in sorted(zip(*tree.query(tp, predicate="contains"))):
                tint[b] = self.tints[a][1]
        key = [(int(a), tuple(sorted(h)), t) if a >= 0 else None for a, h, t in zip(area, held, tint)]
        # a picture is on the railing's stretches
        mids = shapely.points(mid)
        rails = {}
        for r in self.rails:
            for k in np.nonzero(shapely.distance(r["line"], mids) < 0.8)[0]:
                a, b = S[k]
                if r["line"].distance(shapely.Point(a)) < 1.2 and r["line"].distance(shapely.Point(b)) < 1.2:
                    rails[int(k)] = r
        V, used, lines, sides, tags = {}, {}, [], [], {}

        def sec(k):
            return used.setdefault(k, len(used))

        faces = []
        for m, (a, b) in enumerate(S):
            right, left = key[m], key[m + len(S)]
            rl = rails.get(m)
            if right == left and not (rl and right):
                continue
            if right is None:
                a, b, right, left = b, a, left, right
            num = []
            flags = 1 if left is None else 4
            if self.bends:
                a, b = (tuple(round(v) for v in self.bent(*c)) for c in (a, b))
                if a == b:
                    continue
            for me, other, start, end in ((right, left, a, b), (left, right, b, a)):
                if me is None:
                    num.append(0xFFFF)
                    continue
                lo = hi = mi = "-"
                x = None
                yo = 0
                M = A[me[0]]
                if other is None:
                    mi = M.wall
                else:
                    O = A[other[0]]
                    if O.floor > M.floor:
                        lo = M.wall if O.floor >= M.ceil and M.top != "F_SKY1" else O.riser
                    if O.ceil < M.ceil and O.top != "F_SKY1":
                        hi = M.wall
                    if O.door:
                        hi = O.door
                    if rl:
                        mi = rl["tex"]
                        if rl.get("decal"):
                            x = 0
                        elif rl["rise"]:
                            # one picture for each step, and another for who sees it go down
                            low, top = (self.bent(*c) for c in rl["line"].coords)
                            up = math.dist(start, low) < math.dist(end, low)
                            mi = stair_rail(mi, rl["rise"], up)
                            x = round(math.dist(start, low if up else top))
                        yo = rl["z"] - max(M.floor, O.floor)
                        flags |= 16 | (1 if rl["block"] else 0)
                num.append(len(sides))
                sides.append((x, yo, hi, lo, mi, sec(me)))
                if x is None:
                    # what is seen on it: its own picture, or that of a floor in the air
                    shown = next((t for t in (mi, lo, hi) if t != "-"), None) or (me[1], me[2], other[1], other[2])
                    faces.append((len(sides) - 1, shown, start, end))
            # Line_SetIdentification with a solid middle texture, and how high that is
            stops = rl.get("barrier", 0) if rl else 0
            solid = rl and not stops and not rl.get("decal") and rl["h"] + (2 * rl["rise"][1] if rl["rise"] else 0)
            lines.append((V.setdefault(a, len(V)), V.setdefault(b, len(V)), flags, *((121, (0, 32, 0, solid, 0)) if solid else (121, (0, 0, stops, 0, 0)) if stops else (0, (0,) * 5)), *num))
        for n, x in run_on(faces).items():
            sides[n] = (round(x) % 1024, *sides[n][1:])
        # the parts that are somewhere else: one box for each floor in the air, with a line for each tag
        where = {}
        for k in used:
            t = (k[1], k[2])
            if t != ((), None):
                tags.setdefault(t, len(tags) + 1)
        sectors = [
            (A[k[0]].floor, A[k[0]].ceil, A[k[0]].flat, A[k[0]].top, A[k[0]].light, A[k[0]].special, tags.get((k[1], k[2]), 0))
            for k in used
        ]
        X0 = X = 0
        Y = [-9000]

        def box(ts, sector, texs, special):
            nonlocal X
            w = 16 * max(len(ts), 2)
            if X + w > 14000:
                X = X0
                Y[0] -= 64
            p = [(X + 16 * i, Y[0]) for i in range(w // 16 + 1)]
            ring = [(X, Y[0] + 32)] + [(x, Y[0] + 32) for x in (X + w,)] + p[::-1]
            s = len(sectors)
            sectors.append(sector)
            i0 = 0
            X += w + 32
            # clockwise, so that the front is inside
            for q, (a, b) in enumerate(zip(ring, ring[1:] + ring[:1])):
                t = ts[q - 2] if 2 <= q < 2 + len(ts) else None
                sides.append((0, 0, *texs, s))
                v = [V.setdefault(c, len(V)) for c in (a, b)]
                lines.append((*v, 1, 150 if t else 0, (*special, t & 255, t >> 8) if t else (0,) * 5, len(sides) - 1, 0xFFFF))

        for i, dk in enumerate(self.decks):
            ts = [n for (h, t), n in tags.items() if i in h]
            if ts:
                box(
                    ts,
                    (dk["bot"], dk["top"], dk["under"], dk["flat"], dk["light"] if dk["light"] is not None else 168, 69 if dk["flat"].startswith("NUKAGE") else 0, 0),
                    ("#%03d" % dk["alpha"] if dk["alpha"] else "-", "-", dk["side"]),
                    (10, dk["kind"] - 281, dk["like"]),
                )
        for c in sorted({t for _, t in tags if t}):
            box([n for (h, t), n in tags.items() if t == c], (0, 64, "FLOOR0_1", "FLOOR0_1", 160, 0, 0), (c, "-", "-"), (4, 4, 0))
        assert len(lines) < 32000 and len(sides) < 65000
        th = []
        for x, y, z, a, k, more in self.deco:
            (x0, y0), (x1, y1) = self.bent(x, y), self.bent(x + 8 * math.cos(math.radians(a)), y + 8 * math.sin(math.radians(a)))
            th.append((round(x0), round(y0), z, round(math.degrees(math.atan2(y1 - y0, x1 - x0))) % 360, k, more))
        e = lambda s: s.encode()
        return [
            ("THINGS", b"".join(struct.pack("<7h6B", 0, x, y, z, a, k, 0x07E7, 0, *more, 0, 0, 0) for x, y, z, a, k, more in th)),
            ("LINEDEFS", b"".join(struct.pack("<2HH6B2H", l[0], l[1], l[2], l[3], *l[4], l[5], l[6]) for l in lines)),
            ("SIDEDEFS", b"".join(struct.pack("<hh8s8s8sH", x, y, e(u), e(w), e(m), s) for x, y, u, w, m, s in sides)),
            ("VERTEXES", b"".join(struct.pack("<hh", *p) for p in V)),
            ("SEGS", b""),
            ("SSECTORS", b""),
            ("NODES", b""),
            ("SECTORS", b"".join(struct.pack("<hh8s8shhh", f, c, e(a), e(b), l, s, t) for f, c, a, b, l, s, t in sectors)),
            ("REJECT", b""),
            ("BLOCKMAP", b""),
            ("BEHAVIOR", b"ACS\0\x10\0\0\0" + b"\0" * 16),
        ]

    def ring(self, x, y, f, r=210):
        a = self.under(x, y)
        self.add(self.octa(x, y, r), f + 12, a.ceil, 230, "DLGRATE", a.top, a.wall, "DLKERB")

    def shutter(self, x0, y0, x1, y1, top):
        """a gate through a wall that one can walk over: shut until the attack begins"""
        a = self.under((x0 + x1) // 2, (y0 + y1) // 2)
        self.add(rect(x0, y0, x1, y1), 0, a.ceil, 190, "DLGRATE", a.top, a.wall, "BIGDOOR2")
        self.deck(rect(x0, y0, x1, y1), 144, top, "DLCONC", under="CEIL5_1", side="DLCONC")
        self.deck(rect((x0 + x1) // 2 - 16, y0, (x0 + x1) // 2 + 16, y1), 144 - BEAM, 144, "CEIL5_1", side="BIGDOOR2")
        self.put(GATE, (x0 + x1) // 2, (y0 + y1) // 2)


def pack(path, L):
    body = table = b""
    for n, d in L:
        table += struct.pack("<ii8s", 12 + len(body), len(d), n.encode())
        body += d
    open(path, "wb").write(b"PWAD" + struct.pack("<ii", len(L), 12 + len(body)) + body + table)


def unpack(path):
    d = open(path, "rb").read()
    n, o = struct.unpack("<ii", d[4:12])
    return [
        (m.rstrip(b"\0").decode(), d[a : a + s]) for a, s, m in (struct.unpack("<ii8s", d[o + 16 * i : o + 16 * i + 16]) for i in range(n))
    ]
