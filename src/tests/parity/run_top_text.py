#!/usr/bin/env python3
"""The top of the screen is for the players: when a level starts it is empty, whatever the game
logs while loading, and what players are told (a cheat, a bot that joins, chat) shows there.

Usage: run_top_text.py <DOOM1.WAD> <2x dir>
"""
import os
from concurrent.futures import ThreadPoolExecutor

import dltest

W, H = 640, 400
TOP = 90  # five lines
iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()


def top(name, *args):
    """The top rows of a frame soon after the start, and all that was logged."""
    work = os.path.join(T, name)
    os.mkdir(work)
    frame = os.path.join(work, "frame.ppm")
    dltest.run([dltest.exe(d2), "-window", "-nosound", "-nomonsters", "-width", str(W), "-height", str(H),
                "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-warp", "1", "1", "-framedump", frame,
                "-frametic", "30"] + list(args),
               cwd=work, log=os.path.join(work, "run.log"), limit=60, env=dltest.environment(work))
    if not os.path.exists(frame):
        dltest.fail("%s: no picture" % name)
    with open(frame, "rb") as f:
        view = f.read()[15:]
    # the left half: health bars of the others are on the right
    return b"".join(view[y * W * 3:y * W * 3 + W // 2 * 3] for y in range(TOP)), dltest.read(os.path.join(work, "run.log"), os.path.join(work, "stdout.txt"))


with ThreadPoolExecutor(3) as pool:
    never = pool.submit(top, "never", "+con_hudtime", "0", "+map", "E1M1")
    start = pool.submit(top, "start", "+map", "E1M1")
    told = pool.submit(top, "told", "-keys", "wait:9 do:addbot")
(never, _), (start, log), (told, said) = never.result(), start.result(), told.result()
if "Loading map" not in log:
    dltest.fail("the log does not have the technical text")
if start != never:
    dltest.fail("technical text is on the screen at the start of a level")
if "joined the game" not in said:
    dltest.fail("no bot joined")
if told == never:
    dltest.fail("what the players are told is not on the screen")
print("PASS")
