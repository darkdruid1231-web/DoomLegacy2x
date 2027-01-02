#!/usr/bin/env python3
"""Compare one frame from Doom Legacy 1.48.18 and 2.x (software or OpenGL).

The report is a short text block (resolution, MAE, RMSE, percent of pixels over a
threshold, per-channel error, 3-band and 3x3 breakdown, diff bounding box). A single
3-panel PNG (1.x | 2.x | amplified diff) is written with --png, or automatically when
the scene fails and --png-on-fail is set.

  compare_frames.py selftest
  compare_frames.py report a.ppm b.ppm [--thr 8] [--mae 6] [--pct 5] [--view-only] [--png out.png]
  compare_frames.py run --renderer gl --scene e1m1_open --iwad DOOM1.WAD \\
      --bin1 DIR/doomlegacy --legacy1 DIR/legacy.wad \\
      --bin2 DIR/doomlegacy --legacy2 DIR/legacy.wad [--wads common/wads] [--png out.png]

Without --bin1 and --legacy1 the 1.x frame is the recorded one (ref1x.py).

Exit 0 pass, 1 over tolerance, 2 run error, 77 missing input (ctest skip).
"""
import argparse
import math
import os
import struct
import subprocess
import sys
import tempfile
import zlib

import ref1x

HERE = os.path.dirname(os.path.abspath(__file__))
STBAR = 32  # status-bar height at 320x200; scaled by height/200

# Tolerances are per colour channel on 0..255, and the percent of pixels whose
# largest channel delta exceeds --thr (default 8). view_only ignores the status bar.
# Numbers are filled from the 1.48.18 captures; see README.
SCENES = {
    "e1m1_open": {
        "blurb": "E1M1 spawn: walls, floor, ceiling, weapon, HUD",
        "tic": 15,
        "w": 320,
        "h": 200,
        "warp1": ["-skill", "3", "-warp", "1", "1"],
        "warp2": ["-skill", "3", "-warp", "11"],
        "thr": 8,
        "mae": 2.0,
        "pct": 6.0,
        "gl_mae": 2.0,
        "gl_pct": 9.0,
        "view_only": False,
    },
    "demo1_e1m5": {
        "blurb": "DEMO1 E1M5 tic 250, shotgun and demon",
        "tic": 250,
        "demo": "demo1",
        "w": 320,
        "h": 200,
        "thr": 8,
        "mae": 2.5,
        "pct": 8.0,
        "gl_mae": 7.5,  # the weapon stands on the status bar here, 1.x has it 16 rows of 200 lower
        "gl_pct": 55.0,
        "view_only": False,
    },
    "colortst": {
        "blurb": "colortst.wad as E1M1: legacy colour, fog and water specials",
        "tic": 8,
        "w": 320,
        "h": 200,
        "pwad": "colortst.wad",
        "rename": "E1M1",
        "warp1": ["-skill", "3", "-warp", "1", "1"],
        "warp2": ["-skill", "3", "-warp", "11"],
        "thr": 8,
        "mae": 2.5,
        "pct": 8.0,
        "gl_mae": 2.8,
        "gl_pct": 15.0,
        "view_only": True,
    },
    "e1m1_corona": {
        "blurb": "E1M1 spawn with software coronas on (torches and lamps)",
        "tic": 15,
        "w": 320,
        "h": 200,
        "warp1": ["-skill", "3", "-warp", "1", "1"],
        "warp2": ["-skill", "3", "-warp", "11"],
        "cfg": "gr_coronas 1\ngr_coronasize 1\n",
        "thr": 8,
        "mae": 2.5,
        "pct": 8.0,
        "gl_mae": 2.0,
        "gl_pct": 9.0,
        "view_only": False,
    },
    "e1m1_skygen": {
        "blurb": "E1M1 spawn with skygen extend_bg (deterministic generated sky)",
        "tic": 15,
        "w": 320,
        "h": 200,
        "warp1": ["-skill", "3", "-warp", "1", "1"],
        "warp2": ["-skill", "3", "-warp", "11"],
        "cfg": "skygen 12\n",
        "thr": 8,
        "mae": 3.0,
        "pct": 10.0,
        "gl_mae": 2.0,
        "gl_pct": 9.0,
        "view_only": True,
    },
}

# OpenGL captures use the same scenes. 1.48.18's default filter is Bilinear (value 1);
# 2.x value 1 is LN (linear mag, nearest mip), the closest of its four modes. Coronas
# stay at each engine's default (1.x All, 2.x On). PostFX stays off. Shadows are a 2.x
# addition, so the matched shot turns them off. vid_wait/vsync off so llvmpipe does not
# wait for a retrace. gl_mae/gl_pct are the llvmpipe captures at 640x480 (view MAE: E1M1 1.3,
# colortst 1.9; DEMO1 12.0, still open: blood spray low on the screen and one extra corona).
GL_CFG = (
    "gr_filtermode 1\n"
    "gr_anisotropy 1\n"
    "dynamiclighting 1\n"
    "staticlighting 1\n"
    "gr_fog 1\n"
    "gr_shadows 0\n"
    "gr_redraw 0\n"
    "gr_solid 0\n"
    "gr_grain 0\n"
    "gr_soft 0\n"
    "gr_blocks 0\n"
    "gr_looks_upgraded 1\n"
    "gr_bloom 0\n"
    "gr_ssao 0\n"
    "gr_deferred 0\n"
    "gr_fxaa 0\n"
    "gr_godrays 0\n"
    "gr_volfog 0\n"
    "vsync 0\n"
    "vid_wait 0\n"
)


def read_ppm(path):
    data = open(path, "rb").read()
    if not data.startswith(b"P6"):
        raise ValueError("not a P6 PPM: " + path)
    i = 2
    vals = []
    while len(vals) < 3:
        while i < len(data) and data[i] in b" \t\r\n":
            i += 1
        if i < len(data) and data[i] == ord("#"):
            while i < len(data) and data[i] != ord("\n"):
                i += 1
            continue
        j = i
        while j < len(data) and data[j] not in b" \t\r\n":
            j += 1
        if j == i:
            break
        vals.append(int(data[i:j]))
        i = j
    if len(vals) != 3 or vals[2] != 255:
        raise ValueError("bad PPM header: " + path)
    while i < len(data) and data[i] in b" \t\r":
        i += 1
    if i < len(data) and data[i] == ord("\n"):
        i += 1
    w, h = vals[0], vals[1]
    raw = data[i:]
    need = w * h * 3
    if len(raw) < need:
        raise ValueError("short PPM %s (%d < %d)" % (path, len(raw), need))
    return w, h, raw[:need]


def read_meta(path):
    meta = path + ".meta"
    info = {}
    if os.path.isfile(meta):
        for line in open(meta):
            parts = line.split()
            if len(parts) == 2:
                info[parts[0]] = parts[1]
    return info


def mask_rows(h, view_only):
    if not view_only:
        return 0
    return int(round(STBAR * h / 200.0))


def stats(a, b, w, h, thr, skip_bottom):
    """a, b are packed RGB bytes. Returns a dict of metrics over the unmasked area."""
    limit = h - skip_bottom
    if limit < 1:
        limit = h
    n = 0
    sad = [0.0, 0.0, 0.0]
    sse = 0.0
    differ = 0
    worst = 0
    worst_at = (0, 0, (0, 0, 0), (0, 0, 0))
    # per-pixel max-channel delta, row major, only the compared rows (for bands / bbox)
    delta = bytearray(w * limit)
    for y in range(limit):
        row = y * w * 3
        for x in range(w):
            i = row + x * 3
            dr = abs(a[i] - b[i])
            dg = abs(a[i + 1] - b[i + 1])
            db = abs(a[i + 2] - b[i + 2])
            sad[0] += dr
            sad[1] += dg
            sad[2] += db
            sse += dr * dr + dg * dg + db * db
            m = dr if dr >= dg and dr >= db else (dg if dg >= db else db)
            delta[y * w + x] = m if m < 256 else 255
            if m > thr:
                differ += 1
            if m > worst:
                worst = m
                worst_at = (x, y, (a[i], a[i + 1], a[i + 2]), (b[i], b[i + 1], b[i + 2]))
            n += 1
    mae_ch = [s / n for s in sad]
    mae = sum(mae_ch) / 3.0
    rmse = math.sqrt(sse / (n * 3.0))
    pct = 100.0 * differ / n
    return {
        "mae": mae,
        "rmse": rmse,
        "pct": pct,
        "ch": mae_ch,
        "n": n,
        "differ": differ,
        "worst": worst_at,
        "worst_d": worst,
        "delta": delta,
        "w": w,
        "h": limit,
        "thr": thr,
    }


def bands_and_grid(st):
    w, h, d, thr = st["w"], st["h"], st["delta"], st["thr"]
    def pct_box(x0, y0, x1, y1):
        tot = differ = 0
        for y in range(y0, y1):
            row = y * w
            for x in range(x0, x1):
                tot += 1
                if d[row + x] > thr:
                    differ += 1
        return 100.0 * differ / tot if tot else 0.0
    bands = [pct_box(0, h * i // 3, w, h * (i + 1) // 3) for i in range(3)]
    grid = []
    for gy in range(3):
        for gx in range(3):
            grid.append(pct_box(w * gx // 3, h * gy // 3, w * (gx + 1) // 3, h * (gy + 1) // 3))
    return bands, grid


def main_bbox(st):
    """Bounding box of the largest 4-connected cluster over the threshold."""
    w, h, d, thr = st["w"], st["h"], st["delta"], st["thr"]
    seen = bytearray(w * h)
    best_n = 0
    best = None
    for start in range(w * h):
        if seen[start] or d[start] <= thr:
            continue
        stack = [start]
        seen[start] = 1
        n = 0
        x0 = y0 = 10 ** 9
        x1 = y1 = -1
        while stack:
            p = stack.pop()
            n += 1
            x, y = p % w, p // w
            if x < x0:
                x0 = x
            if y < y0:
                y0 = y
            if x > x1:
                x1 = x
            if y > y1:
                y1 = y
            if x > 0 and not seen[p - 1] and d[p - 1] > thr:
                seen[p - 1] = 1
                stack.append(p - 1)
            if x + 1 < w and not seen[p + 1] and d[p + 1] > thr:
                seen[p + 1] = 1
                stack.append(p + 1)
            if y > 0 and not seen[p - w] and d[p - w] > thr:
                seen[p - w] = 1
                stack.append(p - w)
            if y + 1 < h and not seen[p + w] and d[p + w] > thr:
                seen[p + w] = 1
                stack.append(p + w)
        if n > best_n:
            best_n = n
            best = (x0, y0, x1 - x0 + 1, y1 - y0 + 1, n)
    return best


def format_report(title, w, h, tic, thr, full, view, skip, meta_a, meta_b, limits, view_only):
    bands, grid = bands_and_grid(view if view_only else full)
    box = main_bbox(view if view_only else full)
    use = view if view_only else full
    lines = []
    lines.append("scene %s  %dx%d tic %s thr %d  1x %s  2x %s" % (
        title, w, h, tic, thr, meta_a or "-", meta_b or "-"))
    def row(name, st):
        return "%s mae %.3f rmse %.3f diff %.2f%%  R %.3f G %.3f B %.3f" % (
            name, st["mae"], st["rmse"], st["pct"], st["ch"][0], st["ch"][1], st["ch"][2])
    lines.append(row("full", full))
    lines.append(row("view", view) + "  (masked bottom %d)" % skip)
    lines.append("bands %%diff top %.2f mid %.2f bot %.2f" % (bands[0], bands[1], bands[2]))
    lines.append("grid%%  %5.1f %5.1f %5.1f" % (grid[0], grid[1], grid[2]))
    lines.append("        %5.1f %5.1f %5.1f" % (grid[3], grid[4], grid[5]))
    lines.append("        %5.1f %5.1f %5.1f" % (grid[6], grid[7], grid[8]))
    if box:
        lines.append("bbox %d,%d %dx%d  cluster %dpx" % box)
    else:
        lines.append("bbox none")
    x, y, ca, cb = use["worst"]
    lines.append("worst (%d,%d) 1x %d,%d,%d  2x %d,%d,%d  d %d" % (
        x, y, ca[0], ca[1], ca[2], cb[0], cb[1], cb[2], use["worst_d"]))
    mae_lim, pct_lim = limits
    region = "view" if view_only else "full"
    ok = True
    if mae_lim is not None and use["mae"] > mae_lim:
        ok = False
    if pct_lim is not None and use["pct"] > pct_lim:
        ok = False
    if mae_lim is None and pct_lim is None:
        lines.append("verdict REPORT")
        return "\n".join(lines), True
    lines.append("verdict %s on %s  mae<=%s diff<=%s%%" % (
        "PASS" if ok else "FAIL", region,
        ("%.3f" % mae_lim) if mae_lim is not None else "-",
        ("%.2f" % pct_lim) if pct_lim is not None else "-"))
    return "\n".join(lines), ok


def write_png(path, w, h, rgb):
    def chunk(tag, payload):
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)
    raw = bytearray()
    stride = w * 3
    for y in range(h):
        raw.append(0)
        raw += rgb[y * stride:(y + 1) * stride]
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)


def panel(a, b, w, h):
    gap = 4
    pw, ph = w * 3 + gap * 2, h
    out = bytearray([255]) * (pw * ph * 3)
    def blit(src, ox):
        for y in range(h):
            dst = ((y * pw) + ox) * 3
            s = y * w * 3
            out[dst:dst + w * 3] = src[s:s + w * 3]
    blit(a, 0)
    blit(b, w + gap)
    ox = (w + gap) * 2
    for y in range(h):
        for x in range(w):
            i = (y * w + x) * 3
            j = ((y * pw) + ox + x) * 3
            for c in range(3):
                out[j + c] = min(255, abs(a[i + c] - b[i + c]) * 8)
    return pw, ph, out


def compare_pair(path_a, path_b, thr, mae, pct, view_only, title, tic, png):
    wa, ha, a = read_ppm(path_a)
    wb, hb, b = read_ppm(path_b)
    if (wa, ha) != (wb, hb):
        print("resolution mismatch %dx%d vs %dx%d" % (wa, ha, wb, hb))
        return 2
    ma = read_meta(path_a)
    mb = read_meta(path_b)
    skip = mask_rows(ha, True)
    full = stats(a, b, wa, ha, thr, 0)
    view = stats(a, b, wa, ha, thr, skip)
    meta_a = "bpp %s" % ma.get("bpp", "?")
    meta_b = "bpp %s" % mb.get("bpp", "?")
    if ma.get("tic"):
        meta_a = "tic %s %s" % (ma["tic"], meta_a)
    if mb.get("tic"):
        meta_b = "tic %s %s" % (mb["tic"], meta_b)
    text, ok = format_report(title, wa, ha, tic, thr, full, view, skip, meta_a, meta_b,
                              (mae, pct), view_only)
    print(text)
    fail = not ok
    if png and (fail or png != "-"):
        # png == "-" means caller passed a real path; always written when path is set.
        pw, ph, rgb = panel(a, b, wa, ha)
        write_png(png, pw, ph, rgb)
        print("png %s" % png)
    return 0 if ok else 1


def rename_lump(src, dst, old, new):
    if src.lower().endswith(".zip"):
        import zipfile
        z = zipfile.ZipFile(src)
        name = [n for n in z.namelist() if n.lower().endswith(".wad")][0]
        data = bytearray(z.read(name))
    else:
        data = bytearray(open(src, "rb").read())
    n, off = struct.unpack_from("<ii", data, 4)
    oldb = old.encode("ascii")
    newb = new.encode("ascii")[:8]
    hits = 0
    for i in range(n):
        o = off + 16 * i + 8
        if bytes(data[o:o + 8]).split(b"\0", 1)[0] == oldb:
            data[o:o + 8] = newb + b"\0" * (8 - len(newb))
            hits += 1
    if hits == 0:
        raise SystemExit("no %s lump in %s" % (old, src))
    open(dst, "wb").write(data)


def extract_demo(iwad, which, dst):
    data = open(iwad, "rb").read()
    n, off = struct.unpack_from("<ii", data, 4)
    want = which.upper().encode("ascii")
    for i in range(n):
        pos, size, name = struct.unpack_from("<ii8s", data, off + 16 * i)
        if name.split(b"\0", 1)[0] == want:
            open(dst, "wb").write(data[pos:pos + size])
            return
    raise SystemExit("no %s lump in iwad" % which)


def ensure_hook():
    src = os.path.join(HERE, "framehook.c")
    so = os.path.join(tempfile.gettempdir(), "dl-framehook.so")
    if (not os.path.isfile(so)) or os.path.getmtime(src) > os.path.getmtime(so):
        subprocess.check_call(
            ["gcc", "-shared", "-fPIC", "-O2", "-o", so, src, "-ldl", "-I/usr/include/SDL"])
    return so


def tail(path, n=40):
    if not os.path.isfile(path):
        return ""
    lines = open(path, errors="replace").read().splitlines()
    return "\n".join(lines[-n:])


def launch(cmd, env, cwd, timeout, logpath):
    try:
        with open(logpath, "w") as log:
            p = subprocess.run(cmd, env=env, cwd=cwd, timeout=timeout,
                               stdout=log, stderr=subprocess.STDOUT)
        return p.returncode
    except subprocess.TimeoutExpired:
        return "timeout"


def capture_one(engine, cmd, env, cwd, ppm, timeout, quiet=False, logpath=None):
    logpath = logpath or os.path.join(cwd, engine + ".log")
    rc = launch(cmd, env, cwd, timeout, logpath)
    if os.path.isfile(ppm) and os.path.getsize(ppm) > 32:
        return True, rc
    if not quiet:
        sys.stderr.write("%s failed (%s)\n%s\n" % (engine, rc, tail(logpath, 60)[-2000:]))
    return False, rc


def gl_unavailable(logpath):
    text = tail(logpath, 80)
    for key in (
        "Could not create OpenGL context",
        "Could not set OpenGL vidmode",
        "Hicolor OpenGL mode not available",
        "Could not initialize SDL",
        "No available video device",
        "Could not open display",
        "failed to load driver",
    ):
        if key in text:
            return True
    return False


def _run(args, sc, scene):
    w, h, tic = sc["w"], sc["h"], sc["tic"]
    if args.renderer == "gl":
        # 4:3, where the two agree on shape.  In a wider window 2.x widens the view (Hor+) and
        # keeps the HUD 4:3 while 1.x stretches both, which swamped every other difference.
        w, h = 640, 480
    live = bool(args.bin1 and args.legacy1)
    needed = [("iwad", args.iwad), ("2x", args.bin2), ("legacy2", args.legacy2)]
    if live:
        needed += [("1x", args.bin1), ("legacy1", args.legacy1)]
    for label, path in needed:
        if not path or not os.path.isfile(path):
            print("skipped: missing %s" % label)
            return 77
    if (live and not os.access(args.bin1, os.X_OK)) or not os.access(args.bin2, os.X_OK):
        print("skipped: engine is not executable")
        return 77
    pwad_src = None
    if sc.get("pwad"):
        pwad_src = os.path.join(args.wads, sc["pwad"])
        if not os.path.isfile(pwad_src):
            print("skipped: missing %s" % pwad_src)
            return 77
    work = tempfile.mkdtemp(prefix="dlframe-")
    try:
        cfg = os.path.join(work, "empty.cfg")
        # Loaded before the map, so the spawn frame is not covered by the
        # loading-message overlay and a stray mouse delta cannot turn the player.
        gl = getattr(args, "renderer", "soft") == "gl"
        if gl and live and not os.environ.get("DISPLAY") and not os.environ.get("WAYLAND_DISPLAY"):
            print("skipped: OpenGL capture needs a display (Xvfb)")
            return 77
        open(cfg, "w", newline="\n").write(
            "con_hudtime 0\nuse_mouse 0\ngrabinput 0\ngamma 0\nviewsize 10\nfullscreen 0\n"
            + (GL_CFG if gl else "")
            + (sc.get("cfg") or ""))
        os.mkdir(os.path.join(work, "h1"))
        os.mkdir(os.path.join(work, "h2"))
        files1 = [args.legacy1] if live else []
        files2 = [args.legacy2]
        if pwad_src:
            pwad = pwad_src
            if sc.get("rename"):
                pwad = os.path.join(work, "parity.wad")
                rename_lump(pwad_src, pwad, "MAP01", sc["rename"])
            files1.append(pwad)
            files2.append(pwad)
        extra1 = list(sc.get("warp1") or [])
        extra2 = list(sc.get("warp2") or [])
        if sc.get("demo"):
            extract_demo(args.iwad, sc["demo"], os.path.join(work, sc["demo"] + ".lmp"))
            extra1 = ["-timedemo", sc["demo"]]
            extra2 = ["-timedemo", sc["demo"]]
        ppm1 = os.path.join(work, "a.ppm")
        ppm2 = os.path.join(work, "b.ppm")
        base = ["-iwad", args.iwad, "-width", str(w), "-height", str(h), "-nosound",
                "-window", "-config", cfg]
        if gl:
            base.append("-opengl")
        end1 = extra1 + ["+gamma", "0", "+viewsize", "10", "+fullscreen", "0"]
        cmd1 = [args.bin1] + base + ["-home", os.path.join(work, "h1"), "-file"] + files1 + end1
        cmd2 = [args.bin2] + base + ["-nomouse", "-home", os.path.join(work, "h2"), "-file"] + files2 + extra2
        cmd2 += ["-framedump", ppm2, "-frametic", str(sc.get("tic2", tic)),
                 "+gamma", "0", "+viewsize", "10", "+scalestatusbar", "0"]  # 1.x's default
        if gl:
            cmd2 += ["+gr_liquids", "0"]  # 1.x has no such thing, and its recordings do not know it
        env1 = os.environ.copy()
        if live:
            env1["LD_PRELOAD"] = ensure_hook()
        env1["DL_FRAMEFILE"] = ppm1
        env1["DL_FRAMETIC"] = str(sc.get("tic1", tic))
        env1["DL_FAST"] = "1"
        env1["DL_MAXTICS"] = str(tic + 40)
        env1["SDL_AUDIODRIVER"] = "dummy"
        env2 = os.environ.copy()
        env2.pop("LD_PRELOAD", None)
        env2["SDL_AUDIODRIVER"] = "dummy"
        env2["SDL_RENDER_DRIVER"] = "software"
        if gl:
            env1["DL_FRAMEGL"] = "1"
            for e in (env1, env2):
                e["LIBGL_ALWAYS_SOFTWARE"] = "1"
                e["GALLIUM_DRIVER"] = "llvmpipe"

        def attempt(env, cmd, ppm, tag, driver, quiet):
            e = env.copy()
            if driver:
                e["SDL_VIDEODRIVER"] = driver
            else:
                e.pop("SDL_VIDEODRIVER", None)
            logpath = os.path.join(work, "%s-%s.log" % (tag, driver or "x"))
            got, _rc = capture_one(tag, cmd, e, work, ppm, args.timeout, quiet=quiet, logpath=logpath)
            return got, logpath

        # The dummy video driver has no OpenGL: SDL 3 (2.x) has the offscreen driver for that,
        # SDL 1.2 (1.x) needs a display.
        ok2, log2 = attempt(env2, cmd2, ppm2, "2x", "offscreen" if gl else "dummy", True)
        if not ok2:
            ok2, log2 = attempt(env2, cmd2, ppm2, "2x", None, False)
            if not ok2:
                if gl and gl_unavailable(log2):
                    print("skipped: OpenGL context is not available")
                    return 77
                print("capture failed in %s" % work)
                os.environ["DL_FRAME_KEEP"] = "1"
                return 2
        name = "frame-%s%s" % ("gl-" if gl else "", scene)
        about = {"iwad": ref1x.sha1(args.iwad),
                 "recipe": ref1x.recipe([w, h, "gl" if gl else "soft", cfg] + files1[1 if live else 0:] + end1,
                                        work, {"DL_FRAMETIC": env1["DL_FRAMETIC"]})}
        if not live:
            ref1x.restore(name, about, [ppm1, ppm1 + ".meta"])
        ok1, log1 = (True, None) if not live else attempt(env1, cmd1, ppm1, "1x", None if gl else "dummy", True)
        if not ok1:
            ok1, log1 = attempt(env1, cmd1, ppm1, "1x", None, False)
            if not ok1:
                if gl and gl_unavailable(log1):
                    print("skipped: OpenGL context is not available")
                    return 77
                print("capture failed in %s" % work)
                os.environ["DL_FRAME_KEEP"] = "1"
                return 2
        if live and os.environ.get("DL_1X_RECORD"):
            ref1x.save(name, about, [ppm1, ppm1 + ".meta"])
        mae_lim = sc["gl_mae"] if gl else sc["mae"]
        pct_lim = sc["gl_pct"] if gl else sc["pct"]
        title = "%s (%s%s)" % (scene, "GL " if gl else "", sc["blurb"])
        rc = compare_pair(ppm1, ppm2, sc["thr"], mae_lim, pct_lim, sc["view_only"],
                          title, str(tic), None)
        if args.png or (args.png_on_fail and rc != 0):
            out = args.png or args.png_on_fail
            wa, ha, a = read_ppm(ppm1)
            _, _, b = read_ppm(ppm2)
            pw, ph, rgb = panel(a, b, wa, ha)
            write_png(out, pw, ph, rgb)
            print("png %s" % out)
        if rc != 0:
            os.environ["DL_FRAME_KEEP"] = "1"
            print("kept %s" % work)
        return rc
    finally:
        if os.environ.get("DL_FRAME_KEEP") != "1":
            import shutil
            shutil.rmtree(work, ignore_errors=True)


def selftest():
    d = tempfile.mkdtemp(prefix="dlframe-self-")
    try:
        def ppm(path, pixels):
            h = len(pixels)
            w = len(pixels[0])
            raw = bytearray()
            for row in pixels:
                for rgb in row:
                    raw += bytes(rgb)
            f = open(path, "wb")
            f.write(("P6\n%d %d\n255\n" % (w, h)).encode())
            f.write(raw)
            f.close()
            return w, h
        a = os.path.join(d, "a.ppm")
        b = os.path.join(d, "b.ppm")
        # 6x6, bottom two rows are the "status bar" (32/200 of 6 is 1, so use view math on a taller image)
        # Use height 200-equivalent skip: mask_rows(6) = round(32*6/200) = 1. So last row is masked.
        rows_a = [[(10, 20, 30)] * 6 for _ in range(6)]
        rows_b = [[(10, 20, 30)] * 6 for _ in range(6)]
        rows_b[1][2] = (10, 20, 42)  # dB = 12, over thr 8, one pixel in the view
        rows_b[5][0] = (255, 0, 0)   # status bar, ignored by view_only
        ppm(a, rows_a)
        ppm(b, rows_b)
        wa, ha, pa = read_ppm(a)
        _, _, pb = read_ppm(b)
        full = stats(pa, pb, wa, ha, 8, 0)
        view = stats(pa, pb, wa, ha, 8, mask_rows(ha, True))
        if full["differ"] != 2 or view["differ"] != 1:
            print("selftest differ full %d view %d" % (full["differ"], view["differ"]))
            return 1
        box = main_bbox(view)
        if not box or box[0] != 2 or box[1] != 1:
            print("selftest bbox %s" % (box,))
            return 1
        # identical
        same = stats(pa, pa, wa, ha, 8, 0)
        if same["mae"] != 0 or same["pct"] != 0:
            print("selftest identical mae %s" % same["mae"])
            return 1
        text, ok = format_report("self", wa, ha, "0", 8, full, view, mask_rows(ha, True),
                                  "bpp 8", "bpp 8", (0.0, 0.0), True)
        if ok:
            print("selftest expected fail on a planted pixel")
            return 1
        if "bbox" not in text or "PASS" in text.split("verdict")[-1]:
            print(text)
            return 1
        png = os.path.join(d, "p.png")
        pw, ph, rgb = panel(pa, pb, wa, ha)
        write_png(png, pw, ph, rgb)
        sig = open(png, "rb").read(8)
        if sig != b"\x89PNG\r\n\x1a\n":
            print("selftest png signature")
            return 1
        print("selftest ok")
        return 0
    finally:
        import shutil
        shutil.rmtree(d, ignore_errors=True)


def main(argv):
    p = argparse.ArgumentParser(description="1.x vs 2.x software frame comparison")
    sub = p.add_subparsers(dest="cmd")
    sub.add_parser("selftest")
    r = sub.add_parser("report")
    r.add_argument("a")
    r.add_argument("b")
    r.add_argument("--thr", type=int, default=8)
    r.add_argument("--mae", type=float, default=None)
    r.add_argument("--pct", type=float, default=None)
    r.add_argument("--view-only", action="store_true")
    r.add_argument("--png", default=None)
    r.add_argument("--title", default="report")
    r.add_argument("--tic", default="?")
    u = sub.add_parser("run")
    u.add_argument("--scene", required=True, choices=sorted(SCENES))
    u.add_argument("--renderer", choices=("soft", "gl"), default="soft")
    u.add_argument("--iwad", required=True)
    u.add_argument("--bin1", default=None)
    u.add_argument("--legacy1", default=None)
    u.add_argument("--bin2", required=True)
    u.add_argument("--legacy2", required=True)
    u.add_argument("--wads", default=os.path.join(HERE, "..", "..", "..", "common", "wads"))
    u.add_argument("--png", default=None)
    u.add_argument("--png-on-fail", default=None)
    u.add_argument("--timeout", type=int, default=60)
    args = p.parse_args(argv)
    if args.cmd == "selftest":
        return selftest()
    if args.cmd == "report":
        return compare_pair(args.a, args.b, args.thr, args.mae, args.pct, args.view_only,
                            args.title, args.tic, args.png)
    if args.cmd == "run":
        return _run(args, SCENES[args.scene], args.scene)
    p.print_help()
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
