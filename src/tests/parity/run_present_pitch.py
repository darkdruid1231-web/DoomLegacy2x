#!/usr/bin/env python3
"""The software picture stays straight when SDL pads the surface pitch.

A width that is not a multiple of 4, such as 1366, gets a padded 8-bit pitch.
Reading that pitch shears every row. Exit 77 without the IWAD, the program, or Xvfb.
"""
import ctypes
import ctypes.util
import os
import shutil
import subprocess
import sys
import tempfile
import time

import dltest

iwad, build = dltest.arg(1), dltest.arg(2)
exe = dltest.exe(build)
legacy = dltest.legacy_wad(build)
if not os.path.isfile(iwad) or not os.path.isfile(exe) or not os.path.isfile(legacy):
    dltest.skip("skipped: needs DOOM1.WAD, doomlegacy and legacy.wad")

WIDTH, HEIGHT = 1366, 768  # 1366 is 2 mod 4, so an 8-bit SDL row is 1368 bytes


class XImage(ctypes.Structure):
    _fields_ = [("width", ctypes.c_int), ("height", ctypes.c_int), ("xoffset", ctypes.c_int),
                ("format", ctypes.c_int), ("data", ctypes.c_void_p), ("byte_order", ctypes.c_int),
                ("bitmap_unit", ctypes.c_int), ("bitmap_bit_order", ctypes.c_int),
                ("bitmap_pad", ctypes.c_int), ("depth", ctypes.c_int), ("bytes_per_line", ctypes.c_int),
                ("bits_per_pixel", ctypes.c_int), ("red_mask", ctypes.c_ulong),
                ("green_mask", ctypes.c_ulong), ("blue_mask", ctypes.c_ulong)]


def capture_root():
    lib = ctypes.util.find_library("X11")
    if not lib:
        dltest.skip("skipped: needs libX11 to capture the screen")
    x11 = ctypes.cdll.LoadLibrary(lib)
    x11.XOpenDisplay.restype = ctypes.c_void_p
    x11.XDefaultRootWindow.restype = ctypes.c_ulong
    x11.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
    x11.XGetImage.restype = ctypes.POINTER(XImage)
    x11.XGetImage.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_int,
                              ctypes.c_uint, ctypes.c_uint, ctypes.c_ulong, ctypes.c_int]
    dpy = x11.XOpenDisplay(None)
    if not dpy:
        dltest.fail("could not open DISPLAY to capture the screen")
    root = x11.XDefaultRootWindow(dpy)
    img = x11.XGetImage(dpy, root, 0, 0, WIDTH, HEIGHT, ctypes.c_ulong(~0), 2)  # ZPixmap
    if not img:
        dltest.fail("XGetImage failed")
    im = img.contents
    raw = ctypes.string_at(im.data, im.bytes_per_line * im.height)
    pix = [[(0, 0, 0)] * WIDTH for _ in range(HEIGHT)]
    bpp = im.bits_per_pixel // 8
    for y in range(min(HEIGHT, im.height)):
        row = y * im.bytes_per_line
        for x in range(min(WIDTH, im.width)):
            o = row + x * bpp
            if bpp >= 3:
                b, g, r = raw[o], raw[o + 1], raw[o + 2]
            else:
                r = g = b = raw[o]
            pix[y][x] = (r, g, b)
    x11.XDestroyImage(img)
    x11.XCloseDisplay(dpy)
    return pix


def row_shift(pix, y0, y1):
    best, best_score = 0, -1
    w = len(pix[0])
    for shift in range(-24, 25):
        score = n = 0
        for x in range(0, w, 2):
            xx = x + shift
            if 0 <= xx < w:
                a, b = pix[y0][x], pix[y1][xx]
                score += 765 - abs(a[0] - b[0]) - abs(a[1] - b[1]) - abs(a[2] - b[2])
                n += 1
        if n and score / n > best_score:
            best_score, best = score / n, shift
    return best


xvfb = shutil.which("xvfb-run")
if xvfb and not os.environ.get("DL_PITCH_XVFB"):
    env = dict(os.environ)
    env["DL_PITCH_XVFB"] = "1"
    sys.exit(subprocess.call([xvfb, "-a", "-s", "-screen 0 %dx%dx24" % (WIDTH, HEIGHT),
                              sys.executable, os.path.abspath(__file__), iwad, build], env=env))
if not os.environ.get("DISPLAY"):
    dltest.skip("skipped: needs DISPLAY or xvfb-run")

home = tempfile.mkdtemp(prefix="dl-pitch-")
cmd = [exe, "-home", home, "-software", "-iwad", os.path.abspath(iwad), "-file", legacy,
       "-nosound", "-nomusic", "-warp", "1", "1", "-skill", "1"]
log = open(os.path.join(home, "run.log"), "wb")
proc = subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT)
try:
    # On a busy machine it takes longer until there is a picture.  A blank screen has no shift to measure.
    until = time.time() + 60
    time.sleep(8)
    while True:
        if proc.poll() is not None:
            dltest.fail("the game stopped before the picture could be captured")
        pix = capture_root()
        if min(len(set(pix[HEIGHT - 40])), len(set(pix[HEIGHT - 8]))) > 8:
            break
        if time.time() > until:
            dltest.fail("no picture on the screen after a minute")
        time.sleep(2)
    drift = abs(row_shift(pix, HEIGHT - 40, HEIGHT - 8))
    print("status bar drift over 32 rows: %d px" % drift)
    if drift > 2:
        dltest.fail("the presented picture is sheared by %d px" % drift)
finally:
    proc.terminate()
    try:
        proc.wait(timeout=5)
    except subprocess.TimeoutExpired:
        proc.kill()
    log.close()
    shutil.rmtree(home, ignore_errors=True)
