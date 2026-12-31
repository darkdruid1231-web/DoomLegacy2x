#!/usr/bin/env python3
"""A bad internet connection on this computer: clients talk to LISTEN, the server is at SERVER.

    udp_proxy.py LISTEN SERVER DELAY_MS JITTER_MS LOSS_PERCENT [SEED [HOLD_FILE]]

Every datagram, in either direction, is lost with the given chance, else passed on after
DELAY_MS plus up to JITTER_MS (so datagrams also change places).  While HOLD_FILE exists, the
reliable packets (the events of the game, not its tics) from the server to the second client are
held back, as when one is lost time and again.  Runs until killed.
"""

import heapq
import os
import random
import selectors
import socket
import sys
import time


def udp(bind=None):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    for opt in (socket.SO_RCVBUF, socket.SO_SNDBUF):
        s.setsockopt(socket.SOL_SOCKET, opt, 1 << 21)  # a savegame comes in a burst
    if bind:
        s.bind(bind)
    s.setblocking(False)
    return s


# ENet's commands: the size of each without its data, and where the length of that is, if any
COMMANDS = {1: (8, 0), 2: (48, 0), 3: (44, 0), 4: (8, 0), 5: (4, 0), 6: (6, 4), 7: (8, 6),
            8: (24, 6), 9: (8, 6), 10: (12, 0), 11: (16, 0), 12: (24, 6)}


def has_event(data):
    """Is there a reliable packet, or a piece of one, in this datagram of ENet's?"""
    at = 4 if data[0] & 0x80 else 2
    while at + 4 <= len(data):
        command = data[at] & 15
        if command in (6, 8):
            return True
        if command not in COMMANDS:
            break
        size, length = COMMANDS[command]
        at += size + (int.from_bytes(data[at + length:at + length + 2], "big") if length else 0)
    return False


def main():
    listen, server = int(sys.argv[1]), ("127.0.0.1", int(sys.argv[2]))
    delay, jitter, loss = (float(v) for v in sys.argv[3:6])
    rng = random.Random(int(sys.argv[6]) if len(sys.argv) > 6 else 1)
    hold_file = sys.argv[7] if len(sys.argv) > 7 else None

    sel = selectors.DefaultSelector()
    front = udp(("127.0.0.1", listen))
    sel.register(front, selectors.EVENT_READ, None)
    upstream = {}  # client address -> the socket the server knows it by
    pending = []  # (due time, order, socket, data, address)
    held = []
    order = 0
    print("ready", flush=True)

    while True:
        wait = max(0.0, pending[0][0] - time.monotonic()) if pending else None
        for key, _ in sel.select(wait):
            while True:
                try:
                    data, addr = key.fileobj.recvfrom(65536)
                except OSError:
                    break
                if key.data is None:  # from a client
                    out = upstream.get(addr)
                    if not out:
                        out = upstream[addr] = udp()
                        sel.register(out, selectors.EVENT_READ, addr)
                    to = server
                else:  # from the server
                    out, to = front, key.data
                    if hold_file and list(upstream).index(to) == 1 and os.path.exists(hold_file) and has_event(data):
                        held.append((out, data, to))
                        continue
                if rng.random() * 100 < loss:
                    continue
                due = time.monotonic() + (delay + rng.random() * jitter) / 1000.0
                order += 1
                heapq.heappush(pending, (due, order, out, data, to))
        if held and not os.path.exists(hold_file):
            for out, data, to in held:
                order += 1
                heapq.heappush(pending, (time.monotonic(), order, out, data, to))
            held = []
        while pending and pending[0][0] <= time.monotonic():
            _, _, out, data, to = heapq.heappop(pending)
            try:
                out.sendto(data, to)
            except OSError:
                pass


if __name__ == "__main__":
    main()
