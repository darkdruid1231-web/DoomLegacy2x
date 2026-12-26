#!/usr/bin/env python3
"""Server plus three clients over ENet on localhost, against a real IWAD.

The clients walk forward (-netmove).  The server's state dump must show three player pawns,
and at least one of them must have moved.

Usage: run_enet_multiclient.py <DOOM1.WAD> <dir with doomlegacy and legacy.wad>
Exits 77 when the WAD or the binary is not there.
"""
import os
import sys
import time

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
PORT = int(os.environ.get("DL_TEST_PORT") or 27000 + os.getpid() % 1000)
T = dltest.workdir()
os.makedirs(os.path.join(T, "home"))


def path(name):
    return os.path.join(T, name)


def start(name, args):
    argv = [dltest.exe(d2), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(d2),
            "-statedump", path(name + ".txt")] + args
    return dltest.Game(argv, cwd=T, log=path(name + ".log"), limit=90, env=dltest.environment(path("home")))


def server_failed(message, count=None):
    print("FAIL: " + message)
    if count:
        print("---- server (tail) ----")
        dltest.tail(path("server.log"), count)
    else:
        print(dltest.read(path("server.log")))
    sys.exit(1)


server = start("server", ["-dedicated", "-server", "3", "-port", str(PORT), "-netpace", "20", "-maxtics", "80"])
# The WAD is loaded before the socket opens.  Wait until the server is listening.
for _ in range(80):
    if "ENet server initialized" in dltest.read(path("server.log")):
        break
    if not server.alive():
        server_failed("server exited before it listened")
    time.sleep(0.25)
if "ENet server initialized" not in dltest.read(path("server.log")):
    server_failed("server never opened the ENet socket")

clients = [start("c%d" % n, ["-connect", "127.0.0.1:%d" % PORT, "-netmove", "-maxtics", "120"]) for n in (1, 2, 3)]
server.wait()

log = dltest.read(path("server.log"))
joined = sum("entered the game" in line for line in log.splitlines())
print("players that entered:", joined)
if joined < 3:
    server_failed("wanted 3 clients to join", 30)
if "Starting the game" not in log:
    server_failed("the server never left the wait for players", 20)

# Player pawns are doomednum 1.  Compare an early tic that already has three of them with a
# later one: -netmove makes the clients walk, so a coordinate has to change.
pawns, tic = {}, None
for line in dltest.lines(path("server.txt")):
    field = line.split()
    if line.startswith("T "):
        tic = int(field[1])
        pawns[tic] = []
    elif line.startswith("M 1 ") and tic is not None:
        pawns[tic].append((float(field[2]), float(field[3])))
full = sorted(t for t, found in pawns.items() if len(found) >= 3)
if not full:
    server_failed("no tic had three player pawns", 40)
first, last = full[0], full[-1]
# A spawn settling is a few units; walking for the paced tics is much more.  The players face
# north, and each axis has to be looked at: the lines are sorted, so compare sums.
delta = sum(abs(sum(p[axis] for p in pawns[last][:3]) - sum(p[axis] for p in pawns[first][:3])) for axis in (0, 1))
print("player pawns: tic %d -> tic %d, moved %.1f" % (first, last, delta))
if first == last or delta < 32:
    server_failed("the three players did not walk (spawn settling is not enough)", 40)
print("PASS")
