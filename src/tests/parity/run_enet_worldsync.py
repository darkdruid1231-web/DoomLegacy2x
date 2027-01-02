#!/usr/bin/env python3
"""A server and its clients over ENet must run the same game: every machine's players and
monsters, and its random number index, are compared on every map tic (docs/NETPLAY.md).

patrol  one client on E1M1 with only the player start and a zombieman that a script walks
        between two path nodes (mk_patrol_wad.py): something that must move by itself.
combat  three clients on E1M5, skill 4, who walk, turn, shoot and press use.
join    as combat, but with one client at the start.  Two more join the running game one after
        the other and leave it again before the end: every one must stay in step while it is
        there, and the first one after they have gone.
kick    two clients; the first one's player commits suicide, then the server kicks the second.
maps    two clients from E1M1; the server exits each level at its tic 150, so everyone goes
        through intermission after intermission.  A third joins during the first one.
vote    two clients; one presses fire between the levels and one never does, so the next level
        comes when the intermission's time is up and not before.
vote_late  as vote, but word that the level has ended reaches the second one 8.5 s late, and it
        shoots on until then: none of that is a vote.
smooth  two clients on an uneven connection; the first one runs the tics on an even beat (smoothnet),
        the second one as they arrive.  The first must halt and jump far less.
repair_nudge, repair_massacre   two clients; the second one's game is spoiled at tic 150 (its
        player moved, or every monster killed) and the server has to put it right.
dm      three clients in a deathmatch: dying, respawning and frags.
sides   as dm with one client, two bots and blue against red.  Another client joins the running game,
        and the first one changes sides: all must agree on who is where, by their dumps and by name.
flags   capture the flag in one small room (mk_ctf_wad.py), with two bots and a client who joins
        while the flags change hands: all must agree on where they are and who has them.
bots    two clients, and the server adds two bots.
split   two clients, the first with two players on one screen.
orders  two clients; the server kills a player, then every monster.
migrate three clients; a player hosts, and leaves.  Client 1 takes over and the game goes on.
migrate_crash  the same, but the host is killed and says nothing.
migrate_bots   the host has a bot, which the new host takes over.
migrate_twice  the new host leaves too, and client 2 takes over.
migrate_exit   the host leaves between two levels.
migrate_slow   the host leaves while client 1, next in line, is still loading.  Client 2 takes over
               and client 1 follows.
migrate_ping   client 1 has the worse connection, so client 2 is to take over.
migrate_prefer the host names client 2 with sv_nexthost, so it takes over.
migrate_unreachable  the host names client 1, but the others cannot reach it: client 2 takes over.
migrate_unheard the host names client 1, which never gets the word that it is next: client 2
                takes over, and nobody is left calling a player who is not expecting them.
migrate_handover the host names client 2, then client 1, but client 2 has fallen behind and
                does not hear of it: it must stay next in line, not end up hosting on its own.
migrate_halfway the same change, but it is client 3 that does not hear: client 2 has been told to
                expect client 1, which has not been told anything, so client 2 takes over.
hosted_bots    a player hosts, two clients join, and there is a bot.
crowd   more players than the map has starts (three clients and three bots), and a late joiner.
long    three clients for 3000 tics, leaving the level at tic 600 of every map.
warp    two clients; the server changes to E1M7 with "map" at tic 150 of every map.
polys, hubs, classes   Hexen only: moving polyobjs, travel between the maps of a hub, and the
        three player classes.

Usage: run_enet_worldsync.py <IWAD> <dir with doomlegacy and legacy.wad> [scenario]
DL_CLIENT_DIR=<dir> takes the clients' doomlegacy from there (another build of the same source).
DL_NETSIM="delay jitter loss" puts udp_proxy.py between the clients and the server (ms, ms, %,
each way).  The machines must stay identical whatever the connection does.
DL_TEST_LOGS=<dir> keeps what every machine printed and dumped.
DL_ARGS: more switches for every machine, such as -tracedemo 420:440 -tracefile rnd.txt
Exits 77 when the WAD or the binary is not there.
"""
import os
import shutil
import sys
import time

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
SCENARIO = dltest.arg(3, "patrol")
NETSIM = os.environ.get("DL_NETSIM", "")
if SCENARIO == "vote_late" and not NETSIM:
    NETSIM = "40 150 10"  # inputs that change places, so that some arrive only as repeats
MIGRATIONS = ("migrate", "migrate_crash", "migrate_bots", "migrate_twice", "migrate_exit",
              "migrate_slow", "migrate_ping", "migrate_prefer", "migrate_unreachable", "migrate_unheard",
              "migrate_handover", "migrate_halfway")

# ctest gives each test its own 20 ports (tests/CMakeLists.txt): +0 the server, +1 the proxy,
# +2+n the port client n hosts on if it takes over
PORT = int(os.environ.get("DL_TEST_PORT") or 28000 + os.getpid() % 1000)

T = dltest.workdir()
os.makedirs(os.path.join(T, "home"))


def path(*parts):
    return os.path.join(T, *parts)


MOVE = "-netmove -netfight"
MOVE_DEBUG = MOVE + " -debug game"
s = dict(LIMIT=90,  # seconds a machine may run
         TICS=700, CLIENTS=2, SERVER_ARGS="-warp 15 -skill 4 -debug game", CLIENT_ARGS=MOVE_DEBUG,
         ATTIC="", JOIN_AT=(), JOIN_TICS=0)
PWAD = []

if SCENARIO == "patrol":
    # 148 is MT_NODE in 2.x
    if dltest.run(dltest.script("mk_patrol_wad.py", iwad, 148, path("patrol.wad")),
                  log=path("mk.log")) != 0:
        dltest.fail("no patrol map\n" + dltest.read(path("mk.log")))
    PWAD = [path("patrol.wad")]
    s.update(CLIENTS=1, TICS=100, SERVER_ARGS="", CLIENT_ARGS="-netmove")
elif SCENARIO == "combat":
    s.update(CLIENTS=3, SERVER_ARGS="-warp 15 -skill 4", CLIENT_ARGS=MOVE)
elif SCENARIO == "join":
    s.update(CLIENTS=1, SERVER_ARGS="-warp 15 -skill 4", CLIENT_ARGS=MOVE, JOIN_AT=(150, 250), JOIN_TICS=300)
    # over a bad connection a joiner gets in late: stay until one has left again
    if NETSIM:
        s.update(TICS=1100, LIMIT=150)
elif SCENARIO == "kick":
    # the second client is kicked at tic 250; only the first stays to the end
    s.update(TICS=500, SERVER_ARGS="-warp 15 -skill 4", CLIENT_ARGS=MOVE)
elif SCENARIO == "maps":
    s.update(TICS=500, LIMIT=180, SERVER_ARGS="-warp 11 -skill 4 -debug game",  # two such breaks
             # time to join between two levels, also for a slow machine on a bad line; the
             # game goes on by itself after intermissiontime (15 s)
             CLIENT_ARGS=MOVE_DEBUG + " -interwait 12000",
             ATTIC="150 exitlevel", JOIN_AT=(150,), JOIN_TICS=200)
elif SCENARIO in ("vote", "vote_late"):
    s.update(TICS=250, SERVER_ARGS="-warp 11 -skill 4 -debug game", ATTIC="150 intermissiontime 6; exitlevel")
elif SCENARIO == "smooth":
    NETSIM = NETSIM or "60 60 2"
elif SCENARIO in ("repair_nudge", "repair_massacre"):
    s.update(TICS=900, LIMIT=200)  # repair is on by default
elif SCENARIO == "dm":
    s.update(CLIENTS=3, TICS=1200, SERVER_ARGS="-warp 11 -skill 4 -deathmatch -debug game")
elif SCENARIO == "sides":
    s.update(CLIENTS=1, TICS=1100, SERVER_ARGS="-warp 11 -skill 4 -deathmatch -debug game +teamplay Sides", ATTIC="700 side",
             JOIN_AT=(200,), JOIN_TICS=600)
elif SCENARIO == "flags":
    first_map = "E1M1" if b"E1M1\0" in open(iwad, "rb").read() else "MAP01"
    if dltest.run(dltest.script("mk_ctf_wad.py", path("flags.wad"), first_map, 3), log=path("mk.log")) != 0:
        dltest.fail("no map with flags\n" + dltest.read(path("mk.log")))
    PWAD = [path("flags.wad")]
    s.update(CLIENTS=1, TICS=1500, JOIN_AT=(400,), JOIN_TICS=800,
             SERVER_ARGS="-warp 1 -deathmatch -debug game +teamplay Sides +ctf 1 +capturelimit 0 +flagreturn 5")
elif SCENARIO == "posts":
    # a player who joins later gets the posts from the server, wherever it has put them
    s.update(CLIENTS=1, TICS=1500, JOIN_AT=(400,), JOIN_TICS=800, ATTIC="5 addbot; addbot; addbot",
             SERVER_ARGS="-warp 11 -deathmatch -debug game +teamplay Sides +domination 1 +domtake 0")
elif SCENARIO == "assault":
    # one who joins in the middle of a match gets the goals, the clock and who waits; both rounds, and a goal taken by bots
    # all fall: the attackers are back long before the defenders and take it.  When they do not,
    # the clock ends the round
    s.update(CLIENTS=1, TICS=3000, LIMIT=180, JOIN_AT=(500,), JOIN_TICS=900,
             ATTIC=["5 addbot; addbot; addbot", "200 kill 1; kill 2; kill 3; kill 4; kill 5"],
             SERVER_ARGS="-warp 11 -deathmatch -debug game -nomonsters +teamplay Sides +assault 1 +assaulttake 1 +assaultready 5 "
                         "+assaulttime 1 +assaultgoals 1 +assaultwait 30")
elif SCENARIO == "bots":
    s.update(TICS=900, SERVER_ARGS="-warp 11 -skill 4 -debug game", ATTIC="5 addbot; addbot")
elif SCENARIO == "split":
    pass
elif SCENARIO == "orders":
    s.update(ATTIC="150 kill 1; kill monsters")
elif SCENARIO in MIGRATIONS:
    s.update(CLIENTS=3, LIMIT=150)
    if SCENARIO in ("migrate_twice", "migrate_slow", "migrate_unreachable", "migrate_unheard"):
        s.update(TICS=900, LIMIT=200)
    if SCENARIO in ("migrate_slow", "migrate_ping", "migrate_prefer"):
        s.update(CLIENTS=2)  # two, so that there is one right answer
elif SCENARIO == "hosted_bots":
    # like bots, but the server is a player too
    s.update(TICS=600, LIMIT=150, SERVER_ARGS="-warp 15 -skill 4 -debug game +bots 1")
elif SCENARIO == "crowd":
    s.update(CLIENTS=3, TICS=900, LIMIT=200, SERVER_ARGS="-warp 15 -skill 4 -debug game +bots 3",
             JOIN_AT=(200,), JOIN_TICS=300)
elif SCENARIO == "long":
    # a few minutes of play through several maps, for slow drift
    s.update(CLIENTS=3, TICS=3000, LIMIT=300, SERVER_ARGS="-warp 11 -skill 4 -debug game", ATTIC="600 exitlevel")
elif SCENARIO == "polys":
    # Hexen: every polyobj moves from tic 100 and two clients join while they do
    s.update(CLIENTS=1, SERVER_ARGS="-warp 1 -skill 4 -movepolys 100", CLIENT_ARGS=MOVE + " -movepolys 100",
             JOIN_AT=(150, 250), JOIN_TICS=300)
elif SCENARIO == "hubs":
    # Hexen: to and fro between two maps of a hub.  The second client joins while the first map
    # is stored away, so it must be given that too.
    s.update(CLIENTS=1, TICS=900, LIMIT=200, SERVER_ARGS="-warp 1 -skill 4 -debug game -hubtravel 150",
             CLIENT_ARGS=MOVE + " -hubtravel 150", JOIN_AT=(150,), JOIN_TICS=500)
elif SCENARIO == "classes":
    # Hexen: a fighter, a cleric and a mage with all their weapons, and a fourth who joins
    s.update(CLIENTS=3, TICS=1400, LIMIT=200, SERVER_ARGS="-warp 1 -skill 2 -arm 105",
             CLIENT_ARGS=MOVE + " -arm 105", JOIN_AT=(400,), JOIN_TICS=600)
elif SCENARIO == "warp":
    s.update(TICS=400, SERVER_ARGS="-warp 11 -skill 4", CLIENT_ARGS=MOVE, ATTIC="150 map E1M7")
else:
    dltest.fail("unknown scenario " + SCENARIO)

CLIENTS, TICS, LIMIT, JOIN_AT, JOIN_TICS = (s[k] for k in ("CLIENTS", "TICS", "LIMIT", "JOIN_AT", "JOIN_TICS"))
SERVER_ARGS, CLIENT_ARGS, ATTIC = s["SERVER_ARGS"], s["CLIENT_ARGS"].split(), s["ATTIC"]
KICKED_AT = 250 if SCENARIO == "kick" else 0
REPAIR = SCENARIO[len("repair_"):] if SCENARIO.startswith("repair_") else ""
CLASSES = SCENARIO == "classes"
# Over a bad line the one the host names may be late into the game, and the change to it takes a
# few seconds: give it those, or the one named before rightly takes over (migrate_halfway).
# (Not migrate_exit: the next map starts counting tics again, and the game must run past them.
# Not migrate_slow: its host must leave while client 1 is still loading.)
LATER = NETSIM and SCENARIO not in ("migrate_exit", "migrate_slow")
HOSTQUIT = (360 if LATER else 250) if SCENARIO in MIGRATIONS else 0
HEIR, OTHERS, LEFT = 1, (2, 3), 3
if SCENARIO == "migrate_bots":  # five in all, on a map with four starts
    SERVER_ARGS += " +bots 1"
    LEFT = 4
if SCENARIO == "migrate_exit":
    SERVER_ARGS += " +intermissiontime 8"
    CLIENT_ARGS += ["-interwait", "999999"]
if SCENARIO == "migrate_twice":
    HEIR, OTHERS, LEFT = 2, (3,), 2
# client 1 loads for this long (s): longer than the host stays, shorter than it takes to be dropped
STALL = 20 if SCENARIO == "migrate_slow" else 0
SHORT = 350 if STALL else 0  # a late one gets fewer tics, so as to end before the new host does
if SCENARIO in ("migrate_slow", "migrate_ping", "migrate_prefer"):
    HEIR, OTHERS, LEFT = 2, (1,), 2
# migrate_slow: the host must leave after client 2 knows it is next and while client 1 is still
# loading.  A fixed tic misses on a busy machine, so the host goes when it has heard from client 2.
QUIT_ON_HEIR = SCENARIO == "migrate_slow"

if SCENARIO in ("migrate_unreachable", "migrate_unheard"):
    HEIR, OTHERS = 2, (1, 3)
    HOSTQUIT = 500  # it takes some seconds to find out that nobody answers

# A change of the next host, then the host leaves; DEAF is the client that hears nothing of it
HANDOVER = SCENARIO in ("migrate_handover", "migrate_halfway")
DEAF = {"migrate_handover": 2, "migrate_halfway": 3}.get(SCENARIO, 0)
if HANDOVER:
    HEIR, OTHERS = 2, (1, 3)
    HOSTQUIT = 360  # early enough that the last 300 tics all follow the takeover
    s["LIMIT"] = LIMIT = 150  # in halfway, client 2 first calls on client 1 for a while

# Whom a host is to name (sv_nexthost), so that the pings of a busy machine do not decide the
# test.  migrate_ping leaves it to the pings; in migrate_slow the one named is not ready.
NEXT_HOST = {"migrate_ping": None, "migrate_prefer": 2}.get(SCENARIO, 2 if HANDOVER else 1)
LAG_PORT = PORT + 10  # migrate_ping: client 1 goes through a slow line of its own

# the scenarios name Doom's maps (Heretic has the same); Hexen's are MAP01, MAP02...
NEXT_MAP = "E1M7"
if os.path.basename(iwad).startswith("hexen"):
    NEXT_MAP = "MAP02"
    SERVER_ARGS = SERVER_ARGS.replace("-warp 11", "-warp 1").replace("-warp 15", "-warp 1")
    if SCENARIO == "warp":
        ATTIC = "150 map " + NEXT_MAP


def start(name, args, log):
    """Start a machine in its own directory: the engine writes stdout.txt and friends there."""
    build = d2
    if name.startswith("client"):
        build = os.environ.get("DL_CLIENT_DIR") or d2
    os.makedirs(path(name), exist_ok=True)
    argv = [dltest.exe(build), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(d2)]
    argv += PWAD + os.environ.get("DL_ARGS", "").split() + args
    return dltest.Game(argv, cwd=path(name), log=path(log), limit=LIMIT, env=dltest.environment(path("home")))


def server_log():
    # a dedicated server prints to the console, a playing one to stdout.txt
    return dltest.read(path("server.log"), path("server", "stdout.txt"))


def client_log(number):
    return dltest.read(path("client%d.log" % number), path("client%d" % number, "stdout.txt"))


def reached(tic):
    return any(line.startswith("T %d " % tic) for line in dltest.lines(path("server.txt")))


def server_args():
    attic = []
    if KICKED_AT:
        attic = ["-attic", str(KICKED_AT), "kick 2"]
    if ATTIC:
        attic = [x for a in ([ATTIC] if isinstance(ATTIC, str) else ATTIC) for x in ["-attic"] + a.split(" ", 1)]
    # the server starts when this many players are in
    players, hosted = CLIENTS, ["-dedicated"]
    if SCENARIO == "split":
        players = CLIENTS + 1
    if SCENARIO == "hosted_bots" or HOSTQUIT:
        players, hosted = CLIENTS + 1, MOVE.split()  # the host plays too
    if HOSTQUIT:
        # The host leaves at HOSTQUIT, or later if the one who is to be tested as its successor
        # is not yet known to everybody as next (a busy machine, a bad line)
        leave = "exitlevel; wait 70; quit" if SCENARIO == "migrate_exit" else "quit"
        if QUIT_ON_HEIR:
            hosted += ["-atheir", str(HEIR), "0", "wait 70; quit"]
        elif SCENARIO != "migrate_crash":
            if NEXT_HOST:
                # in migrate_twice the host named takes over first, and HEIR after that one
                first = NEXT_HOST if SCENARIO == "migrate_twice" else HEIR
                attic = ["-atheir", str(first), str(HOSTQUIT), leave]
            else:
                attic = ["-attic", str(HOSTQUIT), leave]
        if HANDOVER:
            # both at a map tic: "wait" counts turns of the loop, which a slow machine skips
            attic = ["-attic", "200", "sv_nexthost 1", "-attic", str(HOSTQUIT), "quit"]
        if NEXT_HOST:
            hosted += ["+sv_nexthost", str(NEXT_HOST)]
    return (["-statedump", path("server.txt")] + hosted
            + ["-server", str(players), "-port", str(PORT), "-netpace", "28", "-maxtics", str(TICS * 3)]
            + SERVER_ARGS.split() + attic
            + (["-attic", "5", "addbot; addbot"] if SCENARIO in ("sides", "flags") else [])
            # whoever has a flag then drops it; bots never take one at the same moment twice
            + (["-atcarry", "300", "kill 1; kill 2; kill 3"] if SCENARIO == "flags" else []))


server = start("server", server_args(), "server.log")
for _ in range(80):
    if "ENet server initialized" in server_log() or not server.alive():
        break
    time.sleep(0.25)
if "ENet server initialized" not in server_log():
    print("FAIL: server never opened the ENet socket")
    print(dltest.read(path("server.log")))
    sys.exit(1)

connect_port = PORT
if NETSIM:
    connect_port = PORT + 1
    proxy = dltest.Game(dltest.script("udp_proxy.py", connect_port, PORT, *NETSIM.split(), 1, path("hold")), log=path("proxy.log"))
    for _ in range(80):
        if "ready" in dltest.read(path("proxy.log")) or not proxy.alive():
            break
        time.sleep(0.25)
    if "ready" not in dltest.read(path("proxy.log")):
        dltest.fail("no proxy")


if SCENARIO == "migrate_ping":
    lag = dltest.Game(dltest.script("udp_proxy.py", LAG_PORT, PORT, 150, 0, 0), log=path("lag.log"))
    for _ in range(80):
        if "ready" in dltest.read(path("lag.log")) or not lag.alive():
            break
        time.sleep(0.25)
    if "ready" not in dltest.read(path("lag.log")):
        dltest.fail("no slow line")


def client(number, tics, extra=()):
    """Start client <number>, which runs <tics> map tics before it quits."""
    args = list(extra)
    # vote: the second player never presses anything between the levels
    if SCENARIO in ("vote", "vote_late") and number == 2:
        args = ["-interwait", "999999"] + args
    if SCENARIO == "smooth":
        args = ["-tictimes", path("times%d.txt" % number), "+smoothnet", "Off" if number == 2 else "On"] + args
    if REPAIR and number == 2:
        args = ["-desync", "150", REPAIR] + args
    if CLASSES:
        args = ["-pclass", str((number - 1) % 3)] + args
    if SCENARIO == "sides" and number == 1:
        args = ["-attic", "300", "side red", "-attic", "330", "side blue", "-attic", "700", "side"] + args
    if SCENARIO == "split" and number == 1:
        args = ["-splitscreen"] + args
    # the first one in will be the next host: it listens here, and stays to the end
    if HOSTQUIT:
        args = ["-port", str(PORT + 2 + number)] + args
        # It must outlast the others, however far behind they fall: whoever it left would
        # rightly carry on alone, and differ.  It is stopped when they are done.
        if number == HEIR:
            tics += 100000
        if SCENARIO == "migrate_twice" and number == 1:
            args = ["-attic", "500", "quit", "+sv_nexthost", "2"] + args
    if SCENARIO == "migrate_unreachable" and number == 1:
        args = ["-deafprobe"] + args
    if SCENARIO == "migrate_unheard" and number == 1:
        args = ["-deafplan"] + args
    name = "client%d" % number
    return start(name, ["-statedump", path(name + ".txt"), "-clientdump"] + CLIENT_ARGS
                 + ["-connect",
                    "127.0.0.1:%d" % (LAG_PORT if SCENARIO == "migrate_ping" and number == 1
                                      else connect_port), "-maxtics", str(tics)] + args, name + ".log")


players = []
if KICKED_AT or SCENARIO == "vote_late":
    players.append(client(1, TICS, ["-attic", "100", "kill me"] if KICKED_AT else []))
    # the second one must be player 2
    for _ in range(80):
        if "(player 1)" in dltest.read(path("server.log")):
            break
        time.sleep(0.25)
    players.append(client(2, TICS))
elif HOSTQUIT:
    # One at a time: their player numbers say who hosts next, so client n must be player n.
    # Starting them in order is not enough; a lost packet lets a later one get in first.
    for n in range(1, CLIENTS + 1):
        if STALL and n == 1:
            players.append(client(n, TICS - SHORT, ["-joinstall", str(STALL)]))
        else:
            players.append(client(n, TICS, ["-planfrozen", "150"] if n == DEAF else []))
        for _ in range(120):
            if "(player %d)" % n in server_log() or not server.alive():
                break
            time.sleep(0.25)
        if "(player %d)" % n not in server_log():
            dltest.fail("client %d did not become player %d" % (n, n))
    if SCENARIO == "migrate_crash":
        # The case is about players who are in the game: each must be running it, too, before
        # the host dies.  One that is still loading Freedoom on a small CI machine is not.
        def playing():
            return all(dltest.blocks(path("client%d.txt" % n)) for n in range(1, CLIENTS + 1))

        def settled():  # the last word on who is next is that everybody knows it
            said = [x for x in server_log().splitlines() if "Telling player" in x or "confirmed as next host" in x]
            return bool(said) and "Player %d is confirmed" % NEXT_HOST in said[-1]

        for _ in range(240):
            if reached(HOSTQUIT) and playing() and settled():
                break
            time.sleep(0.25)
        server.stop(hard=True)
else:
    for n in range(1, CLIENTS + 1):
        players.append(client(n, TICS))

if SCENARIO == "vote_late":
    for _ in range(600):
        if reached(140) or not server.alive():
            break
        time.sleep(0.05)
    open(path("hold"), "w").close()
    # longer than an input's age can say (255 tics), and gone before the next level comes
    time.sleep(8.5)
    os.remove(path("hold"))

number = CLIENTS
for at in JOIN_AT:
    for _ in range(240):
        if reached(at) or not server.alive():
            break
        time.sleep(0.25)
    if not reached(at):
        print("FAIL: the server never reached tic %d" % at)
        print("server's last:", ([x for x in dltest.lines(path("server.txt")) if x.startswith("T ")] or [""])[-1])
        dltest.tail(path("server.log"))
        dltest.tail(path("server", "stdout.txt"))
        sys.exit(1)
    number += 1
    players.append(client(number, JOIN_TICS))

# a kicked client goes back to its title screen and stays there
heir = players[HEIR - 1] if HOSTQUIT else None
for game in (players[:1] if KICKED_AT else players):
    if game is not heir:
        game.wait()
for game in players:
    game.stop()
server.stop()  # it has nobody left to play with


def told(number, text):
    """Did that client see the message?"""
    return text in client_log(number)


def compare(number, tics):
    """From its first tic, block for block, the client's dump must be the server's.

    Tic numbers start over when a level restarts (and when a kicked client plays the title demo),
    so a block is found by what it says, not by its number."""
    who = "client %d" % number
    mine = dltest.blocks(path("client%d.txt" % number))
    theirs = dltest.blocks(path("server.txt"))
    if not mine:  # it never got into the game: say what it and the server printed
        print("---", who)
        dltest.tail(path("client%d.log" % number))
        dltest.tail(path("client%d" % number, "stdout.txt"))
        print("--- server")
        dltest.tail(path("server.log"))
    if len(mine) < tics:
        dltest.fail("%s ran only %d tics" % (who, len(mine)))
    if mine[0] not in theirs:
        dltest.fail("the server never had the first tic of %s:\n%s" % (who, mine[0]))
    first = theirs.index(mine[0])
    for i in range(tics):
        block = theirs[first + i] if first + i < len(theirs) else ""
        if mine[i] != block:
            dltest.fail("%s differs from the server\nserver:\n%s%s:\n%s" % (who, block, who, mine[i]))
    if "M 1 " not in mine[tics - 1]:
        dltest.fail("no players")


def same_at_end(number, tics):
    """Are the last tics this client ran the server's again?"""
    mine = dltest.blocks(path("client%d.txt" % number))[-tics:]
    theirs = dltest.blocks(path("server.txt"))
    if len(mine) < tics or mine[0] not in theirs:
        return False
    first = theirs.index(mine[0])
    return theirs[first:first + tics] == mine


def show_difference(number, tics):
    """Where same_at_end() found the client to part from the server."""
    mine = dltest.blocks(path("client%d.txt" % number))
    theirs = dltest.blocks(path("server.txt"))
    print("client %d: %d tics, the server: %d; compared the last %d" % (number, len(mine), len(theirs), tics))
    mine = mine[-tics:]
    print("client's last:", mine[-1].split("\n")[0], " server's last:", theirs[-1].split("\n")[0])
    if mine[0] not in theirs:
        print("the server never had the first of them:", mine[0].split("\n")[0])
        return
    theirs = theirs[theirs.index(mine[0]):]
    for i, (a, b) in enumerate(zip(mine, theirs)):
        if a != b:
            print("first difference, %d tics in:" % i)
            differing = [(x, y) for x, y in zip(a.split("\n"), b.split("\n")) if x != y]
            for x, y in differing[:3]:
                print("  client:", x)
                print("  server:", y)
            for who, block in (("client", a), ("server", b)):
                print("  players on the %s:" % who, [x for x in block.split("\n") if x.startswith("M 1 ")])
            return
    print("the server has only %d of them" % len(theirs))


def show_departures():
    """When each machine saw players leave (map tics), and how far each one got."""
    for n in range(1, CLIENTS + 1):
        said = client_log(n)
        print("client %d ran %d tics" % (n, len(tic_lines("client%d.txt" % n))))
        for line in grep(said, "left the map at tic", "has left, at tic", "You are the host now")[:12]:
            print("   ", line)


def tic_lines(name):
    return [line for line in dltest.lines(path(name)) if line.startswith("T ")]


def grep(text, *words):
    return [line for line in text.splitlines() if any(word in line for word in words)]


def show_faults():
    for line in grep(dltest.read(path("server.log")), "Consistency", "Repair", "Kick", "savegame")[:30]:
        print(line)


if REPAIR:
    compare(1, TICS)
    if "desync:" not in dltest.read(path("client2", "stdout.txt")):
        dltest.fail("nothing was spoiled")
    log = dltest.read(path("server.log"))
    if "Consistency failure" not in log:
        dltest.fail("no fault was noticed")
    if "Kick node" in log:
        print("FAIL: the player was kicked")
        show_faults()
        sys.exit(1)
    if not same_at_end(2, 300):
        print("FAIL: client 2 is still different at the end")
        show_faults()
        show_difference(2, 300)
        dltest.tail(path("client2", "stdout.txt"), 40)  # whether it heard the server at all
        sys.exit(1)
    print("PASS: client 2 was repaired")
    sys.exit(0)

def since_takeover(number, tics):
    """Whether the last tics this client ran since it last took a game up are the host's."""
    mine = dltest.blocks(path("client%d.txt" % number))
    at = [int(block.split()[1]) for block in mine]
    joined = max([i for i in range(1, len(at)) if at[i] != at[i - 1] + 1], default=0)
    return len(mine) - joined >= 100 and same_at_end(number, min(tics, len(mine) - joined - 1))


if HOSTQUIT:
    if STALL and "You are the host now" in client_log(1):
        dltest.fail("client 1 was made host although it was not in the game yet")
    if "You are the host now" not in client_log(HEIR):
        print("FAIL: client %d never took over" % HEIR)
        dltest.tail(path("client%d.log" % HEIR), 8)
        dltest.tail(path("client%d" % HEIR, "stdout.txt"), 40)  # what the game itself said
        sys.exit(1)
    died = int(tic_lines("server.txt")[-1].split()[1])
    if died >= HOSTQUIT + 150 and not QUIT_ON_HEIR:  # that host goes when client 2 is ready
        dltest.fail("the host was still there at tic %d" % died)
    faults = grep(server_log() + client_log(HEIR), "Consistency failure")
    if faults:
        dltest.fail("the machines disagreed\n" + "\n".join(faults[:4]))
    # from here the new host is the reference
    shutil.copyfile(path("client%d.txt" % HEIR), path("server.txt"))
    for n in OTHERS:
        ran = len(tic_lines("client%d.txt" % n))
        if ran < TICS - (SHORT if n == 1 else 0):
            print("FAIL: client %d stopped after %d tics" % (n, ran))
            dltest.tail(path("client%d.log" % n), 8)
            dltest.tail(path("client%d" % n, "stdout.txt"), 30)
            sys.exit(1)
        if not since_takeover(n, 300):
            show_difference(n, 300)
            show_departures()
            dltest.fail("client %d differs from the new host" % n)
    # counted, not read off the last one: the numbers start over with a new map
    ran = len(tic_lines("server.txt"))
    if ran < HOSTQUIT + 300:
        dltest.fail("the game ended after %d tics" % ran)
    # the old host's own player is gone, everyone else is there
    if "goes on with %d players" % LEFT not in client_log(HEIR):
        dltest.fail("not %d players:\n%s" % (LEFT, "\n".join(grep(client_log(HEIR), "goes on with"))))
    print("PASS: the game went on with client %d as host" % HEIR)
    sys.exit(0)

if KICKED_AT:
    compare(1, TICS)
    compare(2, KICKED_AT - 50)
    if not told(1, "has been kicked"):
        dltest.fail("client 1 was not told of the kick")
else:
    for n in range(1, CLIENTS + 1):
        compare(n, TICS)
        # the server waited for it, so it was there from the start
        if not dltest.blocks(path("client%d.txt" % n))[0].startswith("T 1 "):
            dltest.fail("client %d was not there from the start" % n)

if SCENARIO == "flags":
    states = {line.split()[3] for line in dltest.lines(path("server.txt")) if line.startswith("M flag ")}
    if states != {"0", "1", "2"}:  # at home, carried, on the floor
        dltest.fail("the flags did not change hands: %s" % sorted(states))

if SCENARIO == "assault":
    rounds = {line.split()[3] for line in dltest.lines(path("server.txt")) if line.startswith("M assault ")}
    if rounds != {"0", "1"}:
        dltest.fail("the sides did not change places")

n = CLIENTS
for at in JOIN_AT:
    n += 1
    compare(n, JOIN_TICS)
    # it must have joined a game that was already running
    # (in maps it arrives between two levels, so its first tic is the next level's first)
    if SCENARIO not in ("maps", "hubs") and int(tic_lines("client%d.txt" % n)[0].split()[1]) <= at:
        dltest.fail("client %d did not join a running game" % n)


def level_starts(number):
    return sum(line.startswith("T 1 ") for line in tic_lines("client%d.txt" % number))


if SCENARIO == "hubs":
    loaded = grep(dltest.read(path("client2", "stdout.txt")), "Loading map MAP0")
    if not loaded or "Loading map MAP02" not in loaded[0]:
        dltest.fail("client 2 did not join while the first map was stored")
    if len(grep(server_log(), "Loading a hubsave")) < 3:
        dltest.fail("no travel back to a stored map")

if SCENARIO in ("maps", "warp"):
    # the clients must really have been through the level changes
    if level_starts(1) < 3:
        dltest.fail("client 1 did not get through two level changes")
    if SCENARIO == "warp":
        if "Loading map " + NEXT_MAP not in dltest.read(path("client1", "stdout.txt")):
            dltest.fail("client 1 never went to " + NEXT_MAP)
    elif "when the next level has started" not in dltest.read(path("server.log")):
        # Hexen sends the hub save at once, so the Doom wait message is not printed.
        joined = "Joined the running game." in dltest.read(path("client3", "stdout.txt"))
        if not joined:
            dltest.fail("client 3 did not join between two levels")

# the server compares each client's checksum of the world with its own all along
if SCENARIO == "orders" and "monsters killed" not in dltest.read(path("server.log")):
    dltest.fail("the server killed no monsters")
faults = grep(dltest.read(path("server.log")), "Consistency failure")
if faults:
    dltest.fail("the consistency check found a fault:\n" + "\n".join(faults[:3]))


def logged(text):
    """Did the server and the first client both write it?"""
    return text in dltest.read(path("server.log")) and told(1, text)


if SCENARIO == "sides":
    where = grep(server_log(), ": Blue", ": Red")
    if len(where) != 4 or where != grep(client_log(1), ": Blue", ": Red"):
        dltest.fail("who is on which side:\n%s\nclient 1:\n%s" % ("\n".join(where), "\n".join(grep(client_log(1), ": Blue", ": Red"))))
    if sum(": Blue" in x for x in where) != 2:
        dltest.fail("the sides are not even")

if SCENARIO == "maps" and not logged("everyone wants to skip"):
    # Hexen hub travel does not use the Doom/Heretic intermission skip vote.
    if "hexen" not in os.path.basename(iwad).lower():
        dltest.fail("the players did not vote to skip")

def stutters(number):
    """How often a client's game stood still for well over a tic, or ran two tics almost at once."""
    times = [int(x) for x in dltest.lines(path("times%d.txt" % number))][150:]
    gaps = [b - a for a, b in zip(times, times[1:])]
    return sum(gap > 45 or gap < 12 for gap in gaps), len(gaps)


if SCENARIO == "smooth":
    (even, tics), (uneven, _) = stutters(1), stutters(2)
    print("stutters in %d tics: %d with smoothnet, %d without" % (tics, even, uneven))
    if uneven < 30:
        dltest.fail("the connection was not uneven")
    # With sanitizers the game itself does not keep an even beat on a slow machine
    if dltest.SLOW < 3 and even * 3 > uneven:
        dltest.fail("smoothnet did not help")
if SCENARIO in ("vote", "vote_late"):
    if level_starts(1) < 2:
        dltest.fail("client 1 never got to the next level")
    if not logged("1 of 2 want to skip"):
        dltest.fail("the one vote was not counted")
    if not logged("intermission time is up"):
        dltest.fail("the timer did not end it")
    if logged("everyone wants to skip"):
        dltest.fail("one vote was enough")

# the others are told who joins and leaves, a joiner not about those who were there before it
if SCENARIO == "join":
    for p in (2, 3):
        if not told(1, "entered the game (player %d)" % p):
            dltest.fail("client 1 was not told that player %d joined" % p)
    if not told(1, "left the game"):
        dltest.fail("client 1 was not told that a player left")
    if told(2, "entered the game (player 1)"):
        dltest.fail("client 2 was told of a player who was there before it")

print("PASS: %d client(s) identical to the server for %d tics" % (CLIENTS, TICS))
