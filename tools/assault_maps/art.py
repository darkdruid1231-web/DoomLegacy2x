"""Draws the pictures for the walls, floors and skies of the big levels, in Doom's colors."""

import numpy as np

PAL = None  # main() gets it
DONE = {}


def noise(h, w, cell, seed):
    """smooth noise that repeats at the edges"""
    r = np.random.default_rng(seed)
    gy, gx = max(1, h // cell[0]), max(1, w // cell[1])
    g = r.random((gy, gx))
    y, x = np.arange(h) * gy / h, np.arange(w) * gx / w
    y0, x0 = y.astype(int), x.astype(int)
    fy, fx = y - y0, x - x0
    fy, fx = (f * f * (3 - 2 * f) for f in (fy, fx))
    a = lambda i, j: g[np.ix_((y0 + i) % gy, (x0 + j) % gx)]
    return a(0, 0) * np.outer(1 - fy, 1 - fx) + a(0, 1) * np.outer(1 - fy, fx) + a(1, 0) * np.outer(fy, 1 - fx) + a(1, 1) * np.outer(fy, fx)


def octaves(h, w, c, seed, n=4):
    return sum(noise(h, w, (max(1, c[0] >> i), max(1, c[1] >> i)), seed + i) / 2**i for i in range(n)) / sum(0.5**i for i in range(n))


def ramp(v, *cols):
    v = np.clip(v, 0, 1) * (len(cols) - 1)
    i = np.minimum(v.astype(int), len(cols) - 2)
    f = (v - i)[..., None]
    c = np.array(cols, float)
    return c[i] * (1 - f) + c[i + 1] * f


def save(name, rgb, alpha=None):
    h, w, _ = rgb.shape
    p = np.clip(rgb, 0, 255).reshape(-1, 3)
    out = np.empty(len(p), int)
    for i in range(0, len(p), 8192):
        out[i : i + 8192] = (((p[i : i + 8192, None] - PAL[None]) * (0.9, 1.1, 0.8)) ** 2).sum(2).argmin(1)
    a = PAL[out].reshape(h, w, 3).astype(np.uint8)
    if alpha is not None:
        a = np.dstack([a, (alpha > 0.5).astype(np.uint8) * 255])
    DONE[name] = a


def bevel(v, y0, y1, x0, x1, up=0.18, down=0.25):
    v[y0, x0:x1] += up
    v[y0:y1, x0] += up * 0.6
    v[y1 - 1, x0:x1] -= down
    v[y0:y1, x1 - 1] -= down * 0.7


G = [(18, 18, 18), (55, 53, 50), (98, 94, 88), (138, 133, 124), (184, 178, 166)]


def slanted(rail, length, rise, up):
    """a railing that goes up by `rise` along `length`, for the side of one step"""
    h, w, depth = rail.shape
    out = np.zeros((h + rise, w, depth), rail.dtype)
    for column in range(min(w, length + 2)):  # the steps are rounded to whole units
        x = column if up else length - 1 - column
        down = min(rise, max(0, round(rise * (1 - x / length))))
        # one post at the foot of each step
        out[down : down + h, column] = rail[:, x if 0 <= x < 3 else 3 + x % 29]
    return out


def main(palette):
    """palette: 768 bytes.  A picture for each name, as red, green, blue and perhaps alpha"""
    global PAL
    PAL = np.frombuffer(palette, np.uint8).reshape(256, 3).astype(int)
    DONE.clear()
    # the concrete of the dam: poured in panels, streaked by water
    h, w = 256, 256
    v = 0.60 + 0.22 * (octaves(h, w, (64, 64), 1) - 0.5) + 0.07 * (np.random.default_rng(2).random((h, w)) - 0.5)
    s = noise(1, w, (1, 8), 3)[0]
    s2 = noise(1, w, (1, 32), 4)[0]
    yy = np.arange(h)[:, None] / h
    v -= np.clip(s * s2 * 1.9 - 0.55, 0, 1)[None] * (0.25 + 0.25 * np.sin(yy * np.pi))
    for y in range(0, h, 64):
        v[y] -= 0.28
        v[(y + 1) % h] += 0.10
    for x in range(0, w, 128):
        v[:, x] -= 0.28
        v[:, x + 1] += 0.08
    for y in range(32, h, 64):
        for x in range(16, w, 32):
            v[y : y + 2, x : x + 2] -= 0.22
    save("DLCONC", ramp(v, *G))
    # the same with a dark band and a yellow line, for the foot of walls
    v2 = v[:64, :128].copy()
    c = ramp(v2, *G)
    c[40:48] = ramp(v2[40:48] + 0.1, (40, 25, 5), (160, 110, 30), (230, 180, 60))
    c[48:] *= 0.55
    save("DLKERB", c)
    # a cliff in layers
    h, w = 256, 256
    n = octaves(h, w, (32, 64), 11, 5)
    r = 1 - abs(2 * octaves(h, w, (64, 32), 21, 5) - 1)
    b = octaves(h, w, (16, 128), 31, 3)
    y, x = np.mgrid[:h, :w]
    st = y + 46 * (n - 0.5) * 2
    lay = octaves(h, 1, (16, 1), 33, 3)[:, 0]
    L = lay[(st.astype(int)) % h]
    v = 0.25 + 0.3 * n + 0.35 * r**2 * 0.7 + 0.45 * (L - 0.5)
    gy = np.roll(v, 2, 0) - v
    gx = np.roll(v, 2, 1) - v
    v = np.clip(0.12 + v * 0.7 - gy * 1.1 - gx * 0.5, 0, 1)
    save("DLCLIFF", ramp(v, (16, 11, 8), (58, 42, 30), (104, 80, 58), (150, 121, 92), (196, 168, 132)))
    save("DLCLIFF2", ramp(v, (10, 10, 12), (40, 40, 44), (76, 76, 80), (116, 116, 118), (160, 160, 160)))
    # falling water and foam
    h, w = 128, 128
    s = octaves(h, w, (64, 4), 41, 2) * 0.6 + noise(h, w, (32, 8), 43) * 0.5
    save("DLFALL", ramp(s * 1.35, (60, 80, 120), (120, 145, 180), (190, 205, 225), (235, 240, 248), (255, 255, 255)))
    s = octaves(64, 64, (16, 16), 51, 3)
    save("DLFOAM", ramp(s * 1.5 - 0.25, (30, 50, 120), (110, 140, 200), (225, 235, 250), (255, 255, 255)))
    # steel: grating, plate, girder
    h = w = 64
    y, x = np.mgrid[:h, :w]
    v = 0.42 + 0.1 * noise(h, w, (8, 8), 61)
    v[((x + y) % 8 < 2) | ((x - y) % 8 < 2)] += 0.2
    v[((x + y) % 8 == 2) | ((x - y) % 8 == 2)] -= 0.15
    for k in (0, 32):
        v[k : k + 2] = 0.75
        v[k + 2] = 0.1
        v[:, k : k + 2] = 0.7
        v[:, k + 2] = 0.15
    save("DLGRATE", ramp(v, (10, 10, 12), (45, 46, 50), (95, 97, 102), (150, 152, 156)))
    h, w = 32, 64
    v = 0.45 + 0.15 * noise(h, w, (8, 16), 62)
    v[:5] += 0.2
    v[27:] += 0.1
    v[5] -= 0.3
    v[26] -= 0.3
    v[31] -= 0.3
    for a in range(4, 64, 16):
        v[1:3, a : a + 2] += 0.3
        v[28:30, a : a + 2] += 0.3
    save("DLGIRD", ramp(v, (14, 12, 12), (60, 52, 48), (112, 98, 88), (168, 150, 132)))

    # see-through: railing, truss, chain, bars, ladder
    def line(a, x0, y0, x1, y1, t=2):
        n = int(max(abs(x1 - x0), abs(y1 - y0))) * 2 + 1
        for i in range(n + 1):
            px, py = round(x0 + (x1 - x0) * i / n), round(y0 + (y1 - y0) * i / n)
            a[max(0, py) : py + t, max(0, px) : px + t] = 1

    h, w = 40, 64
    a = np.zeros((h, w))
    a[0:3] = 1
    a[18:20] = 1
    a[35:38] = 1
    a[:, 0:3] = 1
    a[:, 32:34] = 1
    v = 0.6 + 0.15 * noise(h, w, (8, 8), 63)
    v[0] = 0.95
    v[2] = 0.3
    v[18] = 0.8
    v[:, 2] = 0.3
    save("DLRAIL", ramp(v, (60, 40, 5), (170, 120, 20), (245, 200, 60)), a)
    save("DLRAIL2", ramp(v, (20, 20, 22), (90, 92, 96), (200, 202, 206)), a)
    h, w = 64, 128
    a = np.zeros((h, w))
    a[:6] = 1
    a[58:] = 1
    a[:, :5] = 1
    a[:, 64:69] = 1
    for k in (0, 64):
        line(a, k + 2, 4, k + 62, 58, 4)
        line(a, k + 62, 4, k + 2, 58, 4)
    v = 0.5 + 0.2 * noise(h, w, (8, 8), 64)
    v[:2] += 0.3
    v[5] -= 0.3
    v[58] += 0.25
    v[63] -= 0.3
    save("DLTRUSS", ramp(v, (30, 12, 8), (92, 44, 30), (150, 82, 56), (200, 130, 96)), a)
    # the barrier after a goal: a net of light, as high as the highest way
    h, w = 256, 64
    down, across = np.mgrid[:h, :w]
    a = (((down + across) % 32 < 3) | ((down - across) % 32 < 3) | (down % 16 == 0)).astype(float)
    a[:3] = a[-4:] = 1
    v = 0.55 + 0.3 * noise(h, w, (8, 8), 67)
    v[::16] += 0.25
    save("DLFIELD", ramp(v, (150, 20, 0), (255, 90, 10), (255, 200, 90)), a)
    h, w = 64, 16
    a = np.zeros((h, w))
    v = np.full((h, w), 0.5)
    for k in range(0, 64, 16):
        a[k : k + 10, 4:6] = a[k : k + 10, 10:12] = a[k : k + 2, 4:12] = a[k + 8 : k + 10, 4:12] = 1
        a[k + 7 : k + 17, 7:9] = 1
        v[k : k + 2] = 0.9
        v[k : k + 10, 11] = 0.2
    save("DLCHAIN", ramp(v, (20, 20, 22), (90, 90, 94), (190, 190, 194)), a)
    h, w = 64, 32
    a = np.zeros((h, w))
    a[:, 2:5] = a[:, 27:30] = 1
    for k in range(4, 64, 16):
        a[k : k + 3] = np.where((np.arange(w) > 2) & (np.arange(w) < 29), 1, a[k : k + 3])
    save("DLLADD", ramp(0.6 + 0.2 * noise(h, w, (4, 4), 66), (30, 30, 30), (110, 110, 112), (190, 190, 190)), a)
    # wood: planks, rope railing, timber frame, rails on a bed
    h = w = 64
    v = 0.5 + 0.35 * (octaves(h, w, (4, 64), 71, 2) - 0.5) + 0.1 * noise(h, w, (8, 16), 72)
    for k in range(0, 64, 16):
        v[k] = 0.05
        v[k + 1] += 0.18
        v[k + 15] -= 0.1
        o = (k * 5) % 64
        v[k : k + 16, o] = 0.08
        v[k + 4 : k + 6, (o + 3) % 64] = 0.1
    wood = ((24, 14, 6), (72, 44, 20), (118, 78, 40), (160, 114, 66))
    save("DLPLANK", ramp(v, *wood))
    t = v
    b = t.copy()
    bed = ramp(octaves(64, 64, (8, 8), 73, 3) * 0.7, (16, 12, 10), (70, 58, 48), (120, 104, 88))
    c = bed.copy()
    for k in range(4, 64, 16):
        c[k : k + 7, 4:60] = ramp(t[:7, :56] * 0.9, *wood)
        c[k + 7, 4:60] = (12, 8, 6)
    for k in (12, 48):
        c[:, k : k + 4] = ramp(np.full((64, 4), 0.7) + np.array([0.3, 0.1, -0.1, -0.5]), (20, 20, 22), (110, 112, 116), (220, 222, 226))
    save("DLTRACK", c)
    save("DLTRACK2", c.transpose(1, 0, 2))
    h, w = 40, 64
    a = np.zeros((h, w))
    a[:, 0:4] = 1
    X = np.arange(w)
    for y0 in (3, 19):
        Y = (y0 + 7 * np.sin(X / 63 * np.pi)).astype(int)
        a[Y, X] = a[Y + 1, X] = 1
    save("DLROPE", ramp(0.55 + 0.3 * noise(h, w, (4, 2), 74), (40, 26, 12), (130, 96, 54), (200, 164, 110)), a)
    h, w = 128, 128
    v = 0.5 + 0.3 * (octaves(h, w, (64, 4), 75, 2) - 0.5)
    save("DLTIMB", ramp(np.where((np.arange(w) % 32 < 2)[None], 0.05, v + 0.1 * ((np.arange(w) % 32 == 2)[None])), *wood))
    # castle: blocks, mossy blocks, battlement trim, window, banner, carpet
    h, w = 128, 128
    v = 0.5 + 0.22 * (octaves(h, w, (16, 16), 81) - 0.5)
    r = np.random.default_rng(82)
    for j, y0 in enumerate(range(0, 128, 32)):
        for x0 in range(0, 128, 64):
            x0 += 32 * (j % 2)
            k = r.random() * 0.22 - 0.1
            for x in range(x0, x0 + 64):
                v[y0 : y0 + 32, x % 128] += k
            v[y0 : y0 + 32, x0 % 128] = 0.06
            v[y0 + 1 : y0 + 31, (x0 + 1) % 128] += 0.12
            v[y0 + 1 : y0 + 31, (x0 + 63) % 128] -= 0.15
        v[y0] = 0.06
        v[y0 + 1] += 0.14
        v[y0 + 31] -= 0.17
    stone = ((12, 12, 14), (52, 52, 56), (92, 92, 94), (132, 130, 126), (176, 172, 164))
    save("DLBLOCK", ramp(v * 0.95, *stone))
    m = octaves(h, w, (32, 16), 83, 4)
    m = np.clip((m - 0.5) * 5, 0, 1)[..., None]
    save("DLMOSS", ramp(v * 0.8, *stone) * (1 - m) + ramp(v * 0.9, (6, 14, 4), (28, 52, 18), (62, 98, 38), (104, 140, 64)) * m)
    save("DLFLAG", ramp(v[:64, :64] * 0.8 + 0.05, *stone))
    h, w = 128, 64
    y, x = np.mgrid[:h, :w]
    top = np.hypot(x - 31.5, np.minimum(y - 32, 0)) < 27
    inn = top & (y < 122)
    c = ramp(v[:128, :64], *stone)
    r = np.random.default_rng(84)
    cols = np.array([(190, 20, 20), (30, 50, 200), (240, 190, 40), (40, 130, 40), (240, 120, 30), (110, 40, 150)], float)
    cell = cols[r.integers(0, 6, (16, 8))]
    g = cell[y // 8, (x + (y // 8 % 2) * 4) // 8 % 8] * (0.75 + 0.5 * noise(h, w, (8, 8), 85))[..., None]
    g[(y % 8 == 0) | ((x + (y // 8 % 2) * 4) % 8 == 0)] = (14, 14, 16)
    ro = np.hypot(x - 31.5, y - 38)
    g[(abs(ro - 16) < 1.5) | (abs(x - 31.5) < 1.2)] = (10, 10, 12)
    g[ro < 6] = (255, 220, 90)
    c[inn] = g[inn]
    save("DLGLASS", c)
    h, w = 128, 64
    y, x = np.mgrid[:h, :w]
    a = (x > 5) & (x < 58) & (y < 104 + 20 * (1 - abs(x - 31.5) / 26))
    v = 0.55 + 0.25 * np.sin(x / 5.0) * 0.5 + 0.1 * noise(h, w, (16, 4), 86)
    c = ramp(v, (40, 0, 0), (120, 8, 8), (200, 30, 24))
    e = (x < 9) | (x > 54) | (y < 6)
    c[e] = ramp(v, (70, 40, 5), (190, 140, 30), (240, 200, 80))[e]
    k = (
        (abs(x - 31.5) + abs(y - 50) * 0.7 < 17) & ~(abs(x - 31.5) + abs(y - 50) * 0.7 < 11)
        | (abs(x - 31.5) < 2) & (abs(y - 50) < 34)
        | (abs(y - 42) < 2) & (abs(x - 31.5) < 18)
    )
    c[k] = (235, 200, 90)
    save("DLBANN", c, a.astype(float))
    h = w = 64
    y, x = np.mgrid[:h, :w]
    v = 0.5 + 0.15 * noise(h, w, (4, 4), 87)
    c = ramp(v, (50, 0, 0), (120, 10, 8), (180, 30, 20))
    k = ((x // 8 + y // 8) % 2 == 0) & (abs(x - 31.5) < 20) & (abs(x % 8 - 3.5) + abs(y % 8 - 3.5) < 3)
    c[k] = (200, 150, 50)
    save("DLCARP", c)
    # crystal, salt and ore for the mine
    h, w = 128, 128
    n = octaves(h, w, (32, 16), 91, 4)
    y, x = np.mgrid[:h, :w]
    f = abs(((x + 30 * n) % 32) - 16) / 16
    base = ramp(octaves(h, w, (16, 32), 92) * 0.8, (10, 10, 12), (44, 40, 40), (84, 78, 74))
    k = np.clip((noise(h, w, (32, 32), 93) - 0.55) * 6, 0, 1)[..., None]
    cr = 1 - abs(2 * octaves(h, w, (32, 16), 95, 3) - 1)
    fac = noise(h, w, (16, 8), 96)
    save("DLCRYS", ramp(0.15 + 0.55 * f * fac + 0.35 * cr**4, (4, 8, 60), (30, 50, 170), (110, 130, 240), (235, 240, 255)))
    vein = np.clip((cr - 0.84) * 9, 0, 1) * np.clip((noise(h, w, (64, 64), 97) - 0.25) * 3, 0, 1)
    gy = np.roll(n, 2, 0) - n
    base = ramp(np.clip(0.2 + n * 0.6 - gy * 3, 0, 1), (10, 9, 8), (48, 40, 34), (92, 78, 66), (130, 114, 98))
    save("DLGOLD", base * (1 - vein[..., None]) + ramp(0.3 + 0.7 * n, (90, 50, 5), (210, 150, 30), (255, 235, 130)) * vein[..., None])
    # bridges: the railing, the beam it stands on and the truss under it, in one picture
    solid = lambda p: np.dstack([p, np.full(p.shape[:2], 255, np.uint8)]) if p.shape[2] == 3 else p
    for rail, n in (("DLRAIL", "DLBRID"), ("DLRAIL2", "DLBRID2")):
        r, g, t = (solid(DONE[q]) for q in (rail, "DLGIRD", "DLTRUSS"))
        DONE[n] = np.vstack([np.hstack([r, r]), np.hstack([g, g])[:16], t])
    # the power station: the jacket of a generator, a tall window, polished tiles, a pipe lying down, a glowing core
    h, w = 64, 64
    x = np.arange(w)
    v = 0.55 + 0.2 * noise(h, w, (16, 16), 101)
    v[:, 0] = 0.1
    v[:, 1] += 0.2
    v[:, 32] = 0.2
    c = ramp(v, (40, 8, 4), (120, 30, 14), (186, 62, 30), (230, 120, 70))
    c[:8] = ramp(v[:8], (30, 30, 32), (110, 112, 116), (230, 230, 232))
    c[8] = 8
    c[54:58] = ramp(v[54:58], (60, 40, 5), (230, 180, 50))
    c[58:] *= 0.4
    save("DLTURB", c)
    h, w = 256, 64
    y, x = np.mgrid[:h, :w]
    c = ramp(0.5 + 0.2 * noise(h, w, (16, 16), 102), *G)
    k = (x > 11) & (x < 52) & (y > 20) & (y < 236)
    g = ramp(1 - 0.35 * y / h + 0.1 * noise(h, w, (32, 32), 103), (90, 110, 160), (190, 205, 235), (250, 250, 255))
    g[(x % 10 == 1) | (y % 24 == 0)] = (30, 30, 36)
    c[k] = g[k]
    c[(x == 10) | (x == 53)] = 20
    save("DLWIND", c)
    h = w = 64
    y, x = np.mgrid[:h, :w]
    v = 0.42 + 0.1 * noise(h, w, (16, 16), 104) + 0.22 * ((x // 32 + y // 32) % 2)
    v[(x % 32 == 0) | (y % 32 == 0)] = 0.1
    save("DLTILE", ramp(v, (20, 16, 14), (74, 60, 52), (134, 116, 100), (190, 172, 150)))
    h, w = 64, 128
    y, x = np.mgrid[:h, :w]
    v = 0.15 + 0.75 * np.sin((y + 3) / 70 * np.pi) ** 1.5 + 0.1 * (noise(h, w, (16, 16), 105) - 0.5)
    v[(x % 64 < 6)] += 0.15
    v[(x % 64 == 6)] -= 0.3
    save("DLPIPE", ramp(v, (16, 20, 18), (50, 74, 62), (96, 128, 108), (170, 196, 176)))
    h, w = 64, 64
    y, x = np.mgrid[:h, :w]
    v = 0.55 + 0.45 * np.sin(x / 32 * np.pi * 2) * 0.4 + 0.4 * (noise(h, w, (16, 32), 106) - 0.5)
    c = ramp(v, (0, 60, 0), (40, 180, 30), (160, 255, 110), (250, 255, 230))
    c[y % 32 < 5] = ramp(v, (16, 16, 18), (90, 92, 96))[y % 32 < 5]
    save("DLCORE", c)
    # clear water
    h = w = 128
    n = octaves(h, w, (32, 32), 111, 4)
    r = 1 - abs(2 * n - 1)
    save("DLWATER", ramp(0.25 + 0.4 * n + 0.7 * np.clip(r - 0.8, 0, 1) * 3, (0, 0, 44), (4, 6, 76), (24, 26, 130), (60, 60, 225)))
    # three skies
    h, w = 128, 256
    Y = np.linspace(0, 1, h)[:, None]

    def sky(name, cols, cloud, lit, peaks, near, seed, cover=0.5):
        c = ramp(np.repeat(Y, w, 1) ** 0.8, *cols)
        n = octaves(h, w, (16, 64), seed, 5)
        k = np.clip((n - cover) * 5, 0, 1)[..., None]
        e = np.clip((n - np.roll(n, -2, 0)) * 14 + 0.45, 0, 1)
        c = c * (1 - k * 0.85) + ramp(e, cloud, lit) * k * 0.85
        for hh, col, sd, amp in ((0.62, peaks, seed + 7, 0.22), (0.80, near, seed + 9, 0.16)):
            r = octaves(1, w, (1, 64), sd, 6)[0]
            top = ((hh - amp * (r - 0.3) * 1.6) * h).astype(int)
            m = np.arange(h)[:, None] >= top[None]
            sh = np.clip(0.75 + (np.roll(r, 1) - r) * 14, 0.45, 1.35)[None] * (1 + 0.25 * (octaves(h, w, (16, 8), sd + 1) - 0.5))
            q = np.array(col, float)[None, None] * sh[..., None]
            c = np.where(m[..., None], q, c)
        save(name, c)

    sky(
        "SKYDAM",
        ((40, 50, 96), (96, 96, 140), (214, 140, 96), (255, 200, 110)),
        (90, 70, 90),
        (255, 190, 130),
        (88, 66, 72),
        (44, 34, 34),
        201,
    )
    sky(
        "SKYMINE",
        ((10, 14, 30), (30, 40, 70), (80, 84, 110), (150, 130, 120)),
        (40, 44, 60),
        (120, 120, 140),
        (50, 48, 56),
        (22, 20, 24),
        251,
    )
    sky(
        "SKYKEEP",
        ((6, 6, 16), (30, 16, 40), (110, 24, 24), (220, 80, 24)),
        (14, 10, 18),
        (150, 40, 34),
        (30, 14, 22),
        (10, 6, 8),
        231,
        0.45,
    )
    return DONE
