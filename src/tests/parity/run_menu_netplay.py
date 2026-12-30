#!/usr/bin/env python3
"""Hosting and joining a netgame from the menus, with key presses posted as a keyboard's (-keys).

  lan      the host is picked from the list the LAN search fills
  address  its address is typed in
           Both copies must get into the level and stay identical.
  noanswer an address with nothing there: the player is told
  modern   the same from the new menus: two players share each screen, in a deathmatch, and the host
           waits for the others, and they write to it; modern_noanswer is noanswer there
  screen   with a window (Xvfb): the game shows in the list, and quitting there is clean
           (needs xvfb-run and ImageMagick, or it skips)

Usage: run_menu_netplay.py <DOOM1.WAD> <dir with doomlegacy and legacy.wad> lan|address|noanswer|screen|modern|modern_noanswer
"""
import filecmp
import os
import shutil
import sys
import time

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2), "SKIP: no IWAD or binary")
HOW = dltest.arg(3)
T = dltest.workdir()
# our own port, so that a search finds only our host
PORT = 24000 + os.getpid() % 2000 + (2000 if HOW == "address" else 0)
PORT = int(os.environ.get("DL_TEST_PORT") or PORT)
TICS = 300


def path(*parts):
    return os.path.join(T, *parts)


def game_args(args):
    return [dltest.exe(d2), "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-port", str(PORT),
            "+menustyle", "Modern" if HOW.startswith("modern") else "Classic"] + args


def start(name, args, limit=90):
    os.makedirs(path(name, "home"), exist_ok=True)
    return dltest.Game(game_args(["-headless"] + args), cwd=path(name), log=path(name, "log.txt"), limit=limit,
                       env=dltest.environment(path(name, "home")))


def printed(name):
    return dltest.read(path(name, "stdout.txt"))


# Main menu > Multiplayer > Online Play
ONLINE = "wait:70 esc down enter down enter"
# Host Game > 1 Player > Start Server: down to Start
HOST = ONLINE + " enter enter down down down down down down down enter"
if HOW == "lan":
    # Join Game, give the search a few seconds, down past Refresh, Address and Join to the first server
    JOIN = ONLINE + " down enter wait:200 down down down down wait:10 enter"
else:
    # Join Game, down to Address, type it, down to "Join this address"
    JOIN = ONLINE + " down enter down down enter type:127.0.0.1:%d enter down enter" % PORT

if HOW.startswith("modern"):
    MULTI = "wait:70 esc wait:3 down down enter wait:3 "
    # Host on your network > Deathmatch > Who is playing? > one more, both ready
    HOST = MULTI + "down enter wait:3 right enter wait:3 enter wait:3 type:+ enter right enter type:p"
    # Join a game > past Look on, Look again and the address to the first game > the same
    JOIN = MULTI + "down down down enter wait:200 down down down wait:5 enter wait:3 type:+ enter right enter type:p wait:9"
    # and in the game one writes to the other; Esc and Backspace belong to the chat while it is open.
    # The second player here takes a controller, and has the chat on it
    JOIN += " wait:60 type:t type:oh wait:3 esc type:t type:Hi!! wait:3 enter wait:9 pad:1:on wait:5 pad:1:start wait:5 pad:1:dpup wait:5 pad:1:b wait:5 look"
if HOW == "modern_noanswer":
    said = start("join", ["-keys", MULTI + "down down down enter wait:3 down down enter type:127.0.0.1:9 enter wait:3 type:p "
                          "wait:20 look wait:900 look esc wait:5 look"], limit=45)
    said.wait()
    said = [x for x in printed("join").splitlines() if x.startswith("KEY")]
    # player 1 is called what the user of the computer is called
    before = "KEY enter -> Who is playing? 1- / "
    name = next((x[len(before):] for x in said if x.startswith(before)), "Doomguy")
    for line in ("enter -> Who is playing? 1- / " + name, "look -> Joining / Cancel", "look -> message: No answer from the server",
                 "look -> Who is playing? 1+ / " + name):
        if "KEY " + line not in said:
            print("\n".join(said[-9:]))
            dltest.fail("not there: " + line)
    print("PASS: told that there was no answer")
    sys.exit(0)

if HOW == "noanswer":
    # nothing ends this run but the clock
    start("join", ["-keys", ONLINE + " down enter down down enter type:127.0.0.1:9 enter down enter wait:900 look"],
          limit=45).wait()
    if "KEY look -> message: No answer from the server" not in printed("join"):
        print("FAIL: not told")
        print("\n".join([x for x in printed("join").splitlines() if x.startswith("KEY")][-4:]))
        sys.exit(1)
    print("PASS: told that there was no answer")
    sys.exit(0)

if HOW == "screen":
    tools = [shutil.which(name) for name in ("Xvfb", "xvfb-run", "import", "convert")]
    if os.name == "nt" or not all(tools):
        dltest.skip("SKIP: needs xvfb-run and ImageMagick")
    # The shot has to be taken inside the X server that xvfb-run makes, so this script calls
    # itself there: see "shot" below.

    def shot(name):
        """The Join screen's server rows, as a player sees them; then stop the game."""
        os.makedirs(path(name, "home"))
        env = dltest.environment(path(name, "home"), headless=False, SDL_AUDIODRIVER="dummy",
                                 SDL_RENDER_DRIVER="software")
        code = dltest.run(["xvfb-run", "-a", "-s", "-screen 0 640x400x24", sys.executable, os.path.abspath(__file__),
                           iwad, d2, "shot", path(name + ".ppm"), str(PORT)],
                          cwd=path(name), log=path(name, "shot.log"), limit=60, env=env)
        if code != 0:
            print("FAIL: the game ended with", code)
            dltest.tail(path(name, "log.txt"), 5)
            sys.exit(1)

    shot("nobody")  # "No servers found"
    start("host", ["-keys", HOST + " wait:2000"])
    time.sleep(5)
    shot("somebody")
    if filecmp.cmp(path("nobody.ppm"), path("somebody.ppm"), shallow=False):
        dltest.fail("the list does not show the game")
    print("PASS: the game shows in the list")
    sys.exit(0)

if HOW == "shot":  # run by the "screen" case, inside its X server
    picture, PORT = dltest.arg(4), int(dltest.arg(5))
    game = dltest.Game(game_args(["-window", "-width", "640", "-height", "400", "-keys",
                                  ONLINE + " down enter wait:9000"]), log="log.txt")
    time.sleep(12)
    dltest.run(["import", "-window", "root", "screen.png"], limit=20)
    dltest.run(["convert", "screen.png", "-crop", "540x40+54+206", "+repage", picture], limit=20)
    time.sleep(6)
    ended = not game.alive()
    game.stop()
    # stopping it is how this run ends; one that ended by itself must have ended well
    sys.exit(game.proc.returncode if ended else 0)

host = start("host", ["-statedump", path("host.txt"), "-netpace", "28", "-maxtics", str(TICS + 100), "-keys", HOST])
time.sleep(5)
joiner = start("join", ["-statedump", path("join.txt"), "-clientdump", "-maxtics", str(TICS), "-netmove",
                        "-keys", JOIN])
joiner.wait()
host.wait()


def failed(message):
    print("FAIL: " + message)
    words = ("Error", "Waiting", "Starting", "Connect", "entered")
    for name in ("host", "join"):
        print("---", name)
        found = [x for x in dltest.lines(path(name, "stdout.txt"), path(name, "log.txt"))
                 if (x.startswith("KEY") or any(w in x for w in words)) and "argv" not in x]
        print("\n".join(found[-20:]))
    sys.exit(1)


if HOW == "lan" and "KEY down -> Connect Server / server " not in printed("join"):
    failed("the game was not in the list")
# the host leaves "Public Server" alone: no master server
if "master server" in printed("host"):
    failed("the host announced itself to the master server")
if HOW == "modern" and "KEY down -> Join a game / Doom Legacy server = 2 of 8" not in printed("join"):
    failed("the game was not in the list")
if "Starting the game with %d players" % (4 if HOW == "modern" else 2) not in printed("host"):
    failed("the game did not start")
if HOW == "modern":
    for line in ("type:Hi!! -> closed, chat to all: Hi!!", "esc -> closed", "pad:1:dpup -> closed, chat to all: ", "look -> closed"):
        if "KEY " + line not in printed("join").splitlines():
            failed("not there: " + line)
    # the name before it is the one of the account that runs this
    if ": Hi!!" not in printed("host") or ": oh" in printed("host"):
        failed("the host does not have what was written")
mine = dltest.blocks(path("join.txt"))
if len(mine) < TICS:
    failed("the joiner ran %d tics" % len(mine))


def rows(found):
    """Each dump line with the number of its tic."""
    return {(block.split()[1], line) for block in found for line in block.splitlines()}


# every tic the joiner ran, as the host had it
if rows(mine) - rows(dltest.blocks(path("host.txt"))):
    failed("the joiner differs from the host")
print("PASS: hosted from the menu and joined (%s), identical for %d tics" % (HOW, len(mine)))
