#!/usr/bin/env python3
"""A bad internet connection on this computer: clients talk to LISTEN, the server is at SERVER.

    udp_proxy.py LISTEN SERVER DELAY_MS JITTER_MS LOSS_PERCENT [SEED]

Every datagram, in either direction, is lost with the given chance, else passed on after
DELAY_MS plus up to JITTER_MS (so datagrams also change places).  Runs until killed.
"""

import heapq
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


def main():
    listen, server = int(sys.argv[1]), ("127.0.0.1", int(sys.argv[2]))
    delay, jitter, loss = (float(v) for v in sys.argv[3:6])
    rng = random.Random(int(sys.argv[6]) if len(sys.argv) > 6 else 1)

    sel = selectors.DefaultSelector()
    front = udp(("127.0.0.1", listen))
    sel.register(front, selectors.EVENT_READ, None)
    upstream = {}  # client address -> the socket the server knows it by
    pending = []  # (due time, order, socket, data, address)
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
                if rng.random() * 100 < loss:
                    continue
                due = time.monotonic() + (delay + rng.random() * jitter) / 1000.0
                order += 1
                heapq.heappush(pending, (due, order, out, data, to))
        while pending and pending[0][0] <= time.monotonic():
            _, _, out, data, to = heapq.heappop(pending)
            try:
                out.sendto(data, to)
            except OSError:
                pass


if __name__ == "__main__":
    main()
