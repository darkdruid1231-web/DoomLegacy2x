#!/usr/bin/env python3
"""The modern menus, by keyboard, mouse, finger and controller (-keys), and the way to the classic ones.

  keys     title, new game, saving, loading and deleting, options; a page of the classic menus
           opens from them and leads back
  mouse    a click or a finger opens rows and tabs, and works the hint bar and the buttons of a question
  pad      the same with a controller: d-pad, stick, shoulders, Start
  style    Modern and Classic switch both ways, from the title and in a game
  small    a screen too small for them has the classic menus
  demo     the demos go on beside the title menu, and the player's own rules are back in Options
  look     "Your marine" is in the multiplayer page and in games with others only
  hosting  co-op or deathmatch first, then the rules that count there, for others on the network
  lobby    "Who is playing?": joining, colors, leaving, starting, and playing alone afterwards
  posts    domination, with its own rules, starts with them
  goals    assault the same way, and up and down between the two rows of kinds
  flags    capture the flag is offered when a level has flags, with its own rules, and the level after it
           is one with flags too
  buttons  what a button does is chosen, remembered and done; the gyro speeds appear with gyro aim
  video    every video setting has its page; a new resolution goes away again unless it is kept
  console  its key opens it, but not on a Steam Deck unless the player says so; any button closes it
  episodes pictures for episodes that have none of their own

Usage: run_modern_menus.py <DOOM1.WAD> <2x dir> keys|mouse|pad|style|small|demo|look|episodes|lobby|hosting|flags|posts|goals|match|buttons|console|video
"""
import glob
import os
import re
import struct

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
HOW = dltest.arg(3)
# Freedoom renames the first episode, skill 4, and the quit prompt. Pick the strings
# from the IWAD that was loaded so shareware DOOM1.WAD and Freedoom both run.
_IWAD = open(iwad, "rb").read()
FREEDOOM = b"Outpost Outbreak" in _IWAD or b"FREEDOOM" in _IWAD
QUIT = "(Press Y to exit the program.)" if FREEDOOM else "don't leave yet -- there's a"
EPISODE = "Outpost Outbreak" if FREEDOOM else "Knee-Deep in the Dead"
SKILL = "Bring on the pain." if FREEDOOM else "Hurt me plenty."
T = dltest.workdir()
PLAY = "wait:20 esc wait:3 enter wait:3 enter wait:3 enter wait:40 "  # first episode, usual skill
os.makedirs(os.path.join(T, "home"))


def game_log():
    """What the last game said."""
    with open(os.path.join(T, "stdout.txt"), errors="replace") as said:
        return said.read()


def play(keys, size=(1024, 768), args=(), deck=0):
    """What each key led to, in order."""
    log = os.path.join(T, "log.txt")
    code = dltest.run([dltest.exe(d2), "-headless", "-nosound", "-width", size[0], "-height", size[1],
                       "-iwad", iwad, "-file", dltest.legacy_wad(d2),
                       # -framedump: the frames are drawn, which is what tells the pointer where things are
                       "-framedump", os.path.join(T, "f.ppm"), "-frametic", "100000", "-keys", keys + " quit"] + list(args),
                      cwd=T, log=log, limit=100,
                      env=dltest.environment(home=os.path.join(T, "home"), SteamDeck=deck))
    said = [x for x in dltest.lines(os.path.join(T, "stdout.txt"), log) if x.startswith("KEY ")]
    if code != 0:
        print("\n".join(said[-5:]))
        dltest.fail("the game ended with %d" % code)
    # player 1 is called what the user of the computer is called
    for x in said:
        if " -> Who is playing? 1- / " in x:
            name = x.split(" / ", 1)[1]
            return [y[:-len(name)] + "Doomguy" if y.endswith(" / " + name) else y for y in said]
    return said


def expect(said, *wanted):
    """These came in this order, others between them or not."""
    left = iter(said)
    for want in wanted:
        if not any(x == "KEY " + want for x in left):
            print("\n".join(said))
            dltest.fail("no '%s' where it was due" % want)


def face(out, angle):
    """A WAD with the first map again, where player 1 is alone and starts looking to that angle."""
    with open(iwad, "rb") as f:
        d = f.read()
    n, at = struct.unpack("<ii", d[4:12])
    lumps = [struct.unpack("<ii8s", d[at + 16 * i:at + 16 * i + 16]) for i in range(n)]
    first = [x[2].rstrip(b"\0") for x in lumps].index(b"E1M1")
    body, table = b"", b""
    for start, size, name in lumps[first:first + 11]:
        data = d[start:start + size]
        if name.rstrip(b"\0") == b"THINGS":
            things = [struct.unpack("<5h", data[k:k + 10]) for k in range(0, size, 10)]
            data = b"".join(struct.pack("<5h", x, y, angle, kind, flags) for x, y, _, kind, flags in things if kind == 1)
        table += struct.pack("<ii8s", 12 + len(body), len(data), name)
        body += data
    dltest.write(out, struct.pack("<4sii", b"PWAD", 11, 12 + len(body)) + body + table)


def saves():
    return sorted(f for root, _, files in os.walk(T) for f in files if f.endswith((".sav", ".pic")))


if any("SINGLE PLAYER" in x for x in play("wait:20 esc wait:3")):
    dltest.skip("skipped: built without FreeType, so there are only the classic menus")
if HOW == "keys":
    said = play(PLAY + "esc down enter wait:3 enter wait:30 esc down down enter wait:3 enter wait:30 esc")
    expect(said, "esc -> Main menu / New game", "enter -> closed", "esc -> Paused / Resume",
           "enter -> Save game / Save here", "enter -> closed", "down -> Paused / Load game",
           "enter -> closed", "esc -> Paused / Resume")
    if len(saves()) != 2:
        dltest.fail("a save and its picture are due, there is %s" % saves())
    # delete it: asked first
    said = play("wait:20 esc down down enter wait:3 type:y wait:3 esc type:y wait:3 enter wait:3 enter wait:3 esc "
                "wait:3 look down down enter pgup wait:3 down enter wait:3 esc")
    if len([x for x in said if x.startswith("KEY type:y -> message: ")]) != 2 or saves():
        print("\n".join(said))
        dltest.fail("deleting: left %s" % saves())
    expect(said, "esc -> Main menu / Continue", "enter -> Load game / Empty slot", "look -> Main menu / Load game",
           "pgup -> Options: More / Keyboard bindings",
           "enter -> OPTIONS / Public server", "esc -> Options: More / Server options")
elif HOW == "mouse":
    for how, back, page in ("click", "190", "Controller / Rumble = On"), ("tap", "110", "Touch / Touch controls = Off"):
        # places in thousandths of the window
        said = play("wait:20 esc wait:3 {0}:156:408 wait:3 {0}:484:135 wait:3 {0}:{1}:956 wait:3 {0}:156:552 wait:3 "
                    "{0}:600:500 wait:3 look swipe:156:200:156:552 wait:3 look".format(how, back))
        expect(said, how + ":156:408 -> Options: " + page, how + ":484:135 -> Options: Sound / Sound volume = 15",
               how + ":" + back + ":956 -> Main menu / Options", how + ":156:552 -> message: " + QUIT,
               "look -> Main menu / Quit game")
        if "message" in said[-1]:
            dltest.fail("a finger that slides chooses nothing: %s" % said[-1])
    # fingers have a page of their own, which a controller or the arrows of a keyboard take back, but not
    # Esc: that is the Back of a phone
    said = play("wait:20 tap:500:500 wait:3 tap:156:408 wait:3 esc wait:3 enter wait:3 look pad:0:on wait:5 pad:0:dpdown "
                "wait:9 look tap:900:700 wait:3 look down wait:3 look")
    expect(said, "tap:156:408 -> Options: Touch / Touch controls = Off", "esc -> Main menu / Options",
           "look -> Options: Touch / Touch controls = Off", "look -> Options: Mouse / Mouse look = Off",
           "look -> Options: Touch / Touch turn speed = 100%", "look -> Options: Mouse / Mouse move = On")
elif HOW == "pad":
    steps = [("deck", None), ("a", "Main menu / New game"), ("dpdown", "Main menu / Load game"),
             ("ly:32767", "Main menu / Multiplayer"), ("ly:0", "Main menu / Multiplayer"),
             ("a", "Multiplayer / Play on this screen"), ("dpdown", None), ("dpdown", None), ("dpdown", None),
             ("dpdown", "Multiplayer / Your marine"), ("a", "Player 1 / Name = "),
             ("rightshoulder", "Player 2 / Name = Ranger"), ("b", "Multiplayer / Your marine"),
             ("b", "Main menu / Multiplayer"),
             ("start", "closed"), ("start", "Main menu / New game"), ("a", "Which episode? / " + EPISODE), ("a", "Choose your skill / " + SKILL),
             ("a", "closed"), ("start", "Paused / Resume"), ("start", "closed")]
    said = play("wait:20 " + " ".join("pad:0:%s wait:%d look" % (what, 4 if what[0] == "l" else 9) for what, _ in steps))
    said = [x for x in said if x.startswith("KEY look")]
    for (what, led), saw in zip(steps, said):
        # player 1 is called what the user of the computer is called
        if led and saw != "KEY look -> " + led and not (led.endswith("= ") and led in saw):
            dltest.fail("%s led to '%s', not to '%s'" % (what, saw[12:], led))
elif HOW == "style":
    there = "down down down enter pgup pgup right wait:3 "
    back = "right wait:3 esc wait:3 esc"
    wanted = ("right -> OPTIONS / Menu style", "right -> Options: Menus / Menu style = Modern")
    expect(play("wait:20 esc " + there + back), *wanted + ("esc -> Main menu / Options",))
    expect(play(PLAY + "esc " + there + back), *wanted + ("esc -> Paused / Options", "esc -> closed"))
    # and it is remembered
    play("wait:20 esc " + there)
    expect(play("wait:20 esc wait:3"), "esc -> Main menu / SINGLE PLAYER")
elif HOW == "console":
    # any button closes it, and does nothing else
    said = play(PLAY + "console bs pad:0:deck wait:9 pad:0:b wait:9 look bs pad:0:start wait:9 look console console", args=["+con_key", "Automatic"])
    expect(said, "console -> closed console", "bs -> closed console", "look -> closed", "bs -> closed console",
           "look -> closed", "console -> closed console", "console -> closed")
    # a Steam Deck's buttons may well be keys
    said = play(PLAY + "console bs do:con_key=On console", deck=1)
    expect(said, "console -> closed", "bs -> closed", "console -> closed console")
    # and that is remembered, and a line of the menu
    said = play("wait:20 console wait:3 look console wait:3 esc down down down enter pgup pgup down down down down down right", deck=1)
    expect(said, "look -> closed console", "down -> Options: Menus / Console key = On", "right -> Options: Menus / Console key = Off")
elif HOW == "small":
    expect(play("wait:20 esc wait:3", (320, 200)), "esc -> Main menu / SINGLE PLAYER")
elif HOW == "demo":
    said = play("wait:20 esc wait:420 look down down down enter pgup pgup pgup wait:3 look")
    expect(said, "look -> Main menu / New game", "look -> Options: Game / Crosshair = Off")
elif HOW == "look":
    # how you look matters where others see it: not in a game alone, but in one with two players
    said = play(PLAY + "esc down down down")
    expect(said, "down -> Paused / Load game", "down -> Paused / Options")
    said = play("wait:20 esc down down enter down down down down enter down right right wait:3 esc esc up up enter wait:3 enter wait:3 enter wait:40 "
                "esc down down down enter down left", args=["-splitscreen", "2"])
    expect(said, "right -> Player 1 / Color = Gray",
           "down -> Paused / Your marine", "down -> Player 1 / Color = Brown", "left -> Player 1 / Color = Gray")
elif HOW == "episodes":
    # Freedoom has no picture for its episodes: views of their first levels are made, once.
    # Shareware and registered Doom already have WIMAP pictures, so this check does not apply.
    if not FREEDOOM:
        dltest.skip("skipped: episode pictures are generated only for Freedoom; this IWAD already has them")
    # Freedoom has no picture for its episodes: views of their first levels are made, once
    def pictures():
        return sorted(glob.glob(os.path.join(T, "home", "legacy", "pictures", "*.ppm")))
    # The clock of this mode runs too fast to say how long it takes, and a picture that is not done when the
    # game ends is lost: so each try lasts longer than the one before, for machines where starting is slow.
    for n in range(20):
        if len(pictures()) < 4:
            play("wait:20 esc wait:3 enter wait:%d" % (600 * (n + 1)))
    made = pictures()
    if len(made) != 4 or len(set(open(f, "rb").read() for f in made)) != 4:
        dltest.fail("four different pictures are due, there are %s" % made)
    times = [os.path.getmtime(f) for f in made]
    play("wait:20 esc wait:3 enter wait:30")
    if pictures() != made or [os.path.getmtime(f) for f in made] != times:
        dltest.fail("the pictures were made again")
    # with a map for the second one the first has its map too, and the others are drawn: no views
    data = open(iwad, "rb").read()
    count, table = struct.unpack("<II", data[4:12])
    title = next(data[at:at + size] for at, size, name in struct.iter_unpack("<II8s", data[table:table + count * 16])
                 if name.rstrip(b"\0") == b"TITLEPIC")
    dltest.wad(os.path.join(T, "map.wad"), [("WIMAP1", title)])
    for f in made:
        os.remove(f)
    play("wait:20 esc wait:3 enter wait:600", args=["-file", os.path.join(T, "map.wad")])
    if pictures():
        dltest.fail("episodes with a map got a view: %s" % pictures())
elif HOW == "lobby":
    # everybody joins with their own controller, chooses a color, and says when they are ready
    to = "wait:20 esc down down enter wait:3 enter wait:3 "
    three = "pad:2:on wait:5 pad:2:start wait:9 pad:3:on wait:5 pad:3:start wait:9 "
    said = play(to + "right enter wait:3 enter wait:3 " + three + "pad:2:a wait:9 pad:2:a wait:9 enter "
                "type:p wait:3 esc pad:2:a wait:9 pad:3:a wait:9 type:p wait:60 esc wait:3 down down down enter pgup look "
                "down look", args=["-attic", "20", "deathmatch"])
    expect(said, "enter -> Play on this screen: Deathmatch / Who is playing?", "enter -> Who is playing? 1- / Doomguy",
           "pad:2:start -> Who is playing? 1- 2- / Doomguy", "pad:3:start -> Who is playing? 1- 2- 3- / Doomguy",
           "pad:2:a -> Who is playing? 1- 2+ 3- / Doomguy", "pad:2:a -> Who is playing? 1- 2- 3- / Doomguy",
           "enter -> Who is playing? 1+ 2- 3- / Doomguy", "type:p -> message: Ranger is not ready.",
           "esc -> Who is playing? 1+ 2- 3- / Doomguy", "pad:3:a -> Who is playing? 1+ 2+ 3+ / Doomguy",
           "type:p -> closed", "esc -> Paused / Resume", "look -> Player 3 / Name = Sarge")
    if '"deathmatch" is "1"' not in open(os.path.join(T, "stdout.txt"), errors="replace").read():
        dltest.fail("it is no deathmatch")
    # blue against red: left and right are the sides, and a side can also be "either"
    said = play(to + "right enter wait:3 pgdn " + "down " * 6 + "right look up up up up up up enter wait:3 " + three +
                "pad:2:dpright wait:9 pad:3:dpleft wait:9 type:s type:s pad:3:dpright wait:9 pad:2:dpright wait:9 "
                "pad:3:dpright wait:9 pad:2:a wait:9 pad:3:a wait:9 enter type:p wait:60 do:side", args=["-attic", "20", "teamplay"])
    expect(said, "look -> Play on this screen: Deathmatch / Teams = Blue against red",
           "pad:2:dpright -> Who is playing? 1- 2r- 3- / Doomguy", "pad:3:dpleft -> Who is playing? 1- 2r- 3b- / Doomguy",
           "type:s -> Who is playing? 1b- 2r- 3b- / Doomguy", "type:s -> Who is playing? 1r- 2r- 3b- / Doomguy",
           "pad:3:dpright -> Who is playing? 1r- 2r- 3- / Doomguy", "pad:2:dpright -> Who is playing? 1r- 2r- 3- / Doomguy")
    log = dltest.read(os.path.join(T, "stdout.txt"))
    if '"teamplay" is "3"' not in log and '"teamplay" is "Sides"' not in log or "Ranger: Red" not in log or "Sarge: Red" not in log:
        dltest.fail("the game does not have the sides that were chosen")
    # somebody who comes late still gets in, as this is no network game
    said = play(to + "enter wait:3 enter wait:3 " + "type:+ enter right enter type:p wait:60 pad:2:on wait:5 pad:2:start wait:9 pad:3:on "
                "wait:5 pad:3:start wait:20 esc down down down enter pgup look")
    expect(said, "type:p -> closed", "look -> Player 4 / Name = Phobos")
    # leaving: those behind move up, with their controllers; and up to eight
    said = play(to + "enter wait:3 enter wait:3 " + three + "pad:2:b wait:9 pad:3:a wait:9 pad:2:start wait:9 " + "type:+ " * 6 +
                "right type:x pad:2:y wait:9 pad:2:dpdown wait:9 pad:2:dpright wait:9 pad:2:b wait:9 esc esc wait:3 enter")
    expect(said, "pad:2:b -> Who is playing? 1- 2- / Doomguy", "pad:3:a -> Who is playing? 1- 2+ / Doomguy",
           "pad:2:start -> Who is playing? 1- 2+ 3- / Doomguy", "type:+ -> Who is playing? 1- 2+ 3- 4- 5- 6- 7- 8- / Doomguy",
           "type:x -> Who is playing? 1- 2- 3- 4- 5- 6- 7- / Ranger", "pad:2:b -> Who is playing? 1- 2- 3- 4- 5- 6- 7- / Ranger",
           "esc -> Play on this screen: Co-op / Who is playing?")
    # a game alone after that is a game alone
    said = play(to + "enter wait:3 enter wait:3 " + three + "enter pad:2:a wait:9 pad:3:a wait:9 type:p wait:60 esc wait:3 up up enter "
                "wait:3 type:y wait:30 esc wait:3 enter wait:3 enter wait:3 enter wait:60 esc wait:3 down down down")
    expect(said, "type:p -> closed", "down -> Paused / Options")
elif HOW == "hosting":
    # co-op or deathmatch comes first, and only what counts there is asked
    to = "wait:20 esc down down enter wait:3 down enter wait:3 "
    said = play(to + "enter wait:3 " + "down " * 5 + "esc wait:3 right enter wait:3 " + "down " * 6 + "right down down down pgdn "
                "down enter type:!! enter down down left esc esc wait:3 up enter wait:3 enter wait:3 enter wait:3")
    expect(said, "enter -> What will you play? / Co-op", "enter -> Host on your network: Co-op / Who is playing?",
           "down -> Host on your network: Co-op / Skill = " + SKILL, "down -> Host on your network: Co-op / Friendly fire = Off",
           "right -> What will you play? / Deathmatch", "down -> Host on your network: Deathmatch / Monsters = Off",
           "down -> Host on your network: Deathmatch / Frag limit = 0", "right -> Host on your network: Deathmatch / Teams = Blue against red",
           "down -> Host on your network: Deathmatch / Friendly fire = Off",
           "enter -> Host on your network: Network / Name = Doom Legacy server!!",
           "left -> Host on your network: Network / Wait for = Nobody", "enter -> Play on this screen: Co-op / Who is playing?",
           "enter -> Who is playing? 1- / Doomguy")
    # what was asked is what the game has, and nobody is waited for
    play(to + "right enter wait:3 pgdn down down down left up up up enter wait:3 enter type:p wait:60",
         args=["-attic", "20", "deathmatch"])
    said = dltest.read(os.path.join(T, "stdout.txt"))
    if '"deathmatch" is "1"' not in said or "Waiting for players" in said:
        dltest.fail("it is no deathmatch, or waits")
elif HOW == "flags":
    # the rules of the three modes of blue against red are their own, and do not stay for other games
    asked = "allowrocketjump; allowautoaim; fragsweaponfalling; nomonsters; exitmode; timelimit"
    to = "wait:20 esc down down enter wait:3 enter wait:3 "
    for right, rows, name, minutes in (4, 12, "Assault", "0"), (3, 10, "Domination", "10"):
        said = play(to + "right " * right + "enter wait:3 " + "down look " * rows + "up enter wait:3 " + "down look " * 6 + "esc wait:3 down enter wait:3 enter "
                    "type:p wait:5 type:y wait:60", args=["-attic", "20", asked])
        for no in "Monsters", "Who ends the level", "Skill =":
            if any(no in line for line in said):
                dltest.fail("%s asks for: %s" % (name, no))
        for row in "Drop the weapon = On", "Autoaim allowed = Off", "Rocket jumps = On":
            if not any(row in line for line in said):
                dltest.fail("%s does not say: %s" % (name, row))
        log = dltest.read(os.path.join(T, "stdout.txt"))
        for line in ('"allowrocketjump" is "Yes"', '"allowautoaim" is "No"', '"fragsweaponfalling" is "On"', '"nomonsters" is "On"',
                     '"exitmode" is "any"', '"timelimit" is "%s"' % minutes):
            if line not in log:
                dltest.fail("%s: not %s" % (name, line))
    to = "wait:20 esc down down enter wait:3 enter wait:3 right right "
    said = play(to + "enter wait:3 down down look right left left look")  # Doom's own levels have none, legacy.wad brings some
    level = "look -> Play on this screen: Capture the flag / Level = "
    expect(said, "right -> What will you play? / Capture the flag", level + "Crossfire", level + "Two Keeps")
    room = os.path.join(T, "room.wad")
    if dltest.run(dltest.script("mk_ctf_wad.py", room, "E1M3")) != 0:
        dltest.fail("no map with flags")
    # the level with flags of another file comes first, and again after itself
    said = play(to + "enter wait:3 down down down left down right down down down right look up up up up up up up enter wait:3 enter "
                "type:p wait:60 do:exitlevel wait:3500",
                args=["-file", room, "-attic", "20", "ctf; capturelimit; flagreturn; teamplay; fraglimit"])
    here = "Play on this screen: Capture the flag / "
    expect(said, "enter -> " + here + "Who is playing?", "down -> " + here + "Items = Stay and come back",
           "left -> " + here + "Captures to win = 4", "right -> " + here + "A dropped flag = 25", "look -> " + here + "Bots = 1",
           "type:p -> closed")
    log = dltest.read(os.path.join(T, "stdout.txt"))
    for line in '"ctf" is "On"', '"capturelimit" is "4"', '"flagreturn" is "25"', '"teamplay" is "Sides"', '"fraglimit" is "0"':
        if line not in log:
            dltest.fail("not " + line)
    if log.count("Loading map E1M3") != 2:
        dltest.fail("the next level is not the one with flags")
elif HOW == "posts":
    # domination: the fourth kind, on any level, with its own rules
    said = play("wait:20 esc down down enter wait:3 enter wait:3 right right right look enter wait:3 down down down right down right "
                "down left down down down right look up up up up up up up up enter wait:3 enter type:p wait:60",
                args=["-attic", "20", "domination; domscore; domposts; domtake; ctf; teamplay; fraglimit"])
    here = "Play on this screen: Domination / "
    expect(said, "look -> What will you play? / Domination", "right -> " + here + "Score to win = 125",
           "right -> " + here + "Posts = 4", "left -> " + here + "Taking a post = 1", "look -> " + here + "Bots = 1", "type:p -> closed")
    log = dltest.read(os.path.join(T, "stdout.txt"))
    for line in ('"domination" is "On"', '"domscore" is "125"', '"domposts" is "4"', '"domtake" is "1"', '"ctf" is "Off"',
                 '"teamplay" is "Sides"', '"fraglimit" is "0"', "Post D is at"):
        if line not in log:
            dltest.fail("not " + line)
elif HOW == "goals":
    # assault: the fifth kind, in the second row
    said = play("wait:20 esc down down enter wait:3 enter wait:3 down up right down look left left down up look down right right enter wait:3 "
                "down down look right down right down right down right down right down right down left down right down down right look "
                "up up up up up up up up up up up enter wait:3 enter type:p wait:60",
                args=["-attic", "20", "assault; assaultgoals; assaulttake; assaultready; assaultregroup; assaulttime; assaultwait; assaultarms; domination; ctf; teamplay; timelimit"])
    kinds, here = "What will you play? / ", "Play on this screen: Assault / "
    expect(said, "down -> " + kinds + "Capture the flag", "up -> " + kinds + "Co-op", "look -> " + kinds + "Assault",
           "look -> " + kinds + "Co-op", "look -> " + here + "Level = The Dam", "right -> " + here + "Goals on the way = 4", "right -> " + here + "Taking a goal = 25",
           "right -> " + here + "Defenders get ready = 25", "right -> " + here + "Time to regroup = 25", "right -> " + here + "Minutes for each goal = 3",
           "left -> " + here + "Respawn time = 11", "right -> " + here + "Respawn with = Supplies nearby",
           "look -> " + here + "Bots = 1", "type:p -> closed")
    log = dltest.read(os.path.join(T, "stdout.txt"))
    for line in ('"assault" is "On"', '"assaultgoals" is "4"', '"assaulttake" is "25"', '"assaultready" is "25"', '"assaultregroup" is "25"', '"assaulttime" is "3"',
                 '"assaultwait" is "11"', '"assaultarms" is "Supplies"', '"domination" is "Off"', '"ctf" is "Off"', '"teamplay" is "Sides"', '"timelimit" is "0"'):
        if line not in log:
            dltest.fail("not " + line)
elif HOW == "match":
    # bots play on after the end of a level, everybody dies and comes back
    bots = "do:addbot wait:3 do:addbot wait:3 do:addbot wait:3 "
    for dm in "0", "1":
        play("wait:20 do:deathmatch=%s %swait:200 do:kill=me wait:40 do:exitlevel wait:90 " % (dm, bots) +
             "enter wait:9 enter wait:60 enter wait:7000 do:exitlevel wait:90", args=["-warp", "1", "1"])
        if game_log().count("StartMusic: D_INTER") != 2:
            dltest.fail("two levels were to end")
elif HOW == "frags":
    # everybody is on their own without teams: bots get each other until the frag limit ends the level
    play("wait:20 do:deathmatch=1 do:fraglimit=1 " + "do:addbot wait:3 " * 7 + "wait:9000", args=["-warp", "1", "1", "-nomonsters"])
    if "StartMusic: D_INTER" not in game_log():
        dltest.fail("no frags, or the frag limit does not end the level")
    # blue against red: bots go after the other side, and both begin the next level with nothing, so
    # that a limit they had reached does not end it at once
    play("wait:20 do:deathmatch=1 do:teamplay=Sides " + "do:addbot wait:3 " * 5 + "do:side wait:6000 do:teamfrags do:exitlevel wait:90 "
         "do:fraglimit=1 enter wait:9 enter wait:25", args=["-warp", "1", "1", "-nomonsters"])
    if game_log().count(": Blue") != 3 or game_log().count(": Red") != 3:
        dltest.fail("the sides are not even")
    if not re.search(r"^Blue +\d+ +[1-9]|^Red +[1-9]", game_log(), re.M):
        dltest.fail("no frags for a side")
    if game_log().count("StartMusic: D_INTER") != 1:
        dltest.fail("the frags of one level count in the next one")
elif HOW == "minute":
    # a minute is a minute
    for wait, ends in (600, 0), (9000, 1):
        play("wait:20 do:deathmatch=1 do:fraglimit=50 do:timelimit=1 wait:%d" % wait, args=["-warp", "1", "1"])
        if ("StartMusic: D_INTER" in game_log()) != ends:
            dltest.fail("a level of one minute " + ("goes on and on" if ends else "ended early"))
elif HOW == "buttons":
    options = "wait:20 esc down down down enter wait:3 "
    config = os.path.join(T, "home", "legacy", "config.cfg")
    # L1 fires, R2 opens the map, and so does the upper left one behind (nothing at first)
    said = play(options + "up up enter wait:3 down down down down left left left left left wait:3 down down down "
                "left left left left right right right right right right right right wait:3 look pgdn pgdn right right right right right look esc esc wait:3")
    # a Steam Deck, if this is one, has other names for them
    said = [x.replace("/ L1 =", "/ LB =").replace("/ R2 =", "/ RT =") for x in said]
    expect(said, "up -> Options: Controller / Change buttons", "enter -> Change buttons 1 / A = Use, open doors",
           "down -> Change buttons 1 / LB = Previous weapon", "left -> Change buttons 1 / LB = Fire",
           "down -> Change buttons 1 / RT = Fire", "look -> Change buttons 1 / RT = Map",
           "pgdn -> Change buttons 3 / L4 = Nothing", "look -> Change buttons 3 / L4 = Map",
           "esc -> Options: Controller / Change buttons")
    kept = dltest.read(config)
    for line in "button_l1 fire", "button_r2 map", "button_l4 map":
        if "player 0 " + line not in kept:
            dltest.fail("'%s' is not kept: %s" % (line, [x for x in kept.splitlines() if "button" in x]))
    # and in the game: L1 shoots, RT opens the map and closes it, and does not shoot
    said = play("wait:20 pad:1:on wait:5 pad:1:a wait:10 pad:1:rt:32767 wait:9 look pad:1:rt:-32768 wait:9 look "
                "pad:1:rt:32767 wait:9 look pad:1:rt:-32768 wait:9 pad:1:paddle2 wait:9 look pad:1:paddle2 wait:9 look "
                "do:viewsize=10 pad:1:+leftshoulder wait:15 pad:1:-leftshoulder wait:9", args=["-warp", "1", "1"])
    maps = [" map 0" in x for x in said if x.startswith("KEY look")]
    if maps != [True, True, False, True, False]:
        dltest.fail("the map is not where the buttons should put it: %s" % maps)
    log = dltest.read(os.path.join(T, "stdout.txt"))
    if "pad 1 rumbles" not in log:
        dltest.fail("L1 does not fire")
    if "rumbles" in log.split("viewsize", 1)[0]:
        dltest.fail("a button that opens the map fires")
    # all as it was; the speeds of the gyroscope show while gyro aim is on, if there is one
    said = play(options + "up up enter wait:3 up enter esc wait:3 up up up right down look down look")
    expect(said, "up -> Change buttons 1 / Reset all buttons", "right -> Options: Controller / Gyro aim = On",
           "look -> Options: Controller / Gyro, left and right = 475%", "look -> Options: Controller / Gyro, up and down = 300%")
    if "button_" in dltest.read(config):
        dltest.fail("the buttons are not as usual again")
    said = play("wait:20 pad:1:on wait:5 esc down down down enter wait:3 down down down right look down look")
    expect(said, "look -> Options: Controller / Gyro aim = On", "look -> Options: Controller / Autoaim = On")
elif HOW == "video":
    VIDEO = "wait:20 esc down down down enter pgdn pgdn down down down down down enter "
    said = play(VIDEO + "right look enter wait:3 look wait:560 look right enter wait:3 enter look down down down down "
                        "down down look right pgdn down down right down look pgdn pgdn pgdn esc esc")
    expect(said, "look -> Video: Screen / Display mode = Borderless ?", "look -> message: Keep this picture?",
           "look -> Video: Screen / Display mode = Full Screen",  # by itself
           "look -> Video: Screen / Display mode = Borderless",
           # the software renderer has none, so it does not change
           "look -> Video: Screen / Smooth edges (MSAA) = Off", "right -> Video: Screen / Smooth edges (MSAA) = Off",
           "right -> Video: Classic / Wide status bar = No", "pgdn -> Video: Lights / Dynamic lights = On",
           "pgdn -> Video: Fog and sun / Fog = On", "esc -> Options: Video / Screen and resolution")

    # first a shape, then the sizes that have it, and the picture of a borderless window may be a smaller one;
    # nothing changes before the question
    config = os.path.join(T, "home", "legacy", "config.cfg")
    # (without a screen the picture itself stays the one that -width and -height say)
    said = play(VIDEO + "down look right look down look left look enter wait:3 enter wait:3 esc esc")
    shape = [x.split(" = ")[1] for x in said if "Aspect ratio = " in x]
    size = [x.split(" = ")[1] for x in said if "Resolution = " in x and x.endswith("?")]

    def fits(shape, size):
        w, h = [int(x) for x in size.replace(" ?", "").split(" x ")]
        a, b = [int(x) for x in shape.replace(" ?", "").split(":")]
        return abs(w * b / float(h * a) - 1) < 0.031
    if not shape[-1].endswith("?") or shape[0] in shape[-1] or not size or not all(fits(shape[-1], x) for x in size):
        dltest.fail("the sizes do not have the shape: %s %s" % (shape, size))
    if 'borderlesssize "%s"' % size[-1].replace(" ?", "").replace(" ", "") not in dltest.read(config):
        dltest.fail("the size is not kept: %s" % size)

    # OpenGL has them all.  What was changed by hand is still there after a new start.
    def gl(keys, args=(), wads=()):
        env = dltest.environment(home=os.path.join(T, "home"))
        env["SDL_VIDEODRIVER"] = "offscreen"
        dltest.run([dltest.exe(d2), "-opengl", "-nosound", "-width", 640, "-height", 400, "-iwad", iwad,
                    "-file", dltest.legacy_wad(d2)] + list(wads) + ["-keys", keys + " quit"] + list(args),
                   cwd=T, log=os.path.join(T, "gl.txt"), limit=100, env=env)
        said = dltest.lines(os.path.join(T, "stdout.txt"), os.path.join(T, "gl.txt"))
        if not any("GL init: no errors" in x for x in said):
            print("no OpenGL without a screen here")
            print("PASS")
            raise SystemExit(0)
        return [x for x in said if x.startswith("KEY ")]
    LIGHTS = VIDEO + "pgdn pgdn pgdn "
    said = gl(LIGHTS + "down right right down down down right down down look up right down right esc look esc esc")
    expect(said, "right -> Video: Lights / Shadows = Off", "right -> Video: Lights / Shadows = Round spots", "right -> Video: Lights / Glow size = 125%",
           "look -> Video: Lights / Bloom strength = 40%", "right -> Video: Lights / Bloom = On",
           "right -> Video: Lights / Bloom strength = 45%")
    said = gl(VIDEO + "pgdn pgdn down down right down right right down down down down right right look esc esc")
    expect(said, "right -> Video: Textures / Redraw textures = Walls and floors",
           "right -> Video: Textures / Solid monsters = Turning too", "look -> Video: Textures / Fine grain = 30%")
    said = gl("wait:20 esc down down down enter pgdn pgdn down look down down down down enter pgdn pgdn pgdn "
              "down look down down down look down down look")
    expect(said, "look -> Options: Video / Quality = Medium (changed)", "look -> Video: Lights / Shadows = Round spots",
           "look -> Video: Lights / Glow size = 125%", "look -> Video: Lights / Bloom strength = 45%")
    # what they cost here, and a choice of those that fit; before that there is nothing to choose from
    said = gl("wait:40 esc down down down enter pgdn pgdn up look enter down look enter wait:900 look down left left look down enter look "
              "esc esc", ["-warp", "1", "1", "-nomonsters"])
    expect(said, "look -> Options: Video / What effects cost", "look -> What effects cost / Measure",
           "look -> What effects cost / Measure again", "look -> What effects cost / Aim for = 30 FPS",
           "look -> What effects cost / Choose for me", "esc -> Options: Video / What effects cost")
    if not any("With the settings of now" in x for x in dltest.lines(os.path.join(T, "stdout.txt"), os.path.join(T, "gl.txt"))):
        dltest.fail("nothing was measured")
    # what some of them do to the picture, in a wall that was shot at: marks on it, and smooth edges.
    # The player starts facing the wall: how far a turn takes them depends on how busy the computer is.
    # The news of the controller has faded by the time of the pictures.
    facing = os.path.join(T, "facing.wad")
    face(facing, 135)
    gl("wait:40 pad:1:on wait:10 pad:1:a wait:10 pad:1:rt:32767 wait:150 pad:1:rt:-32768 wait:150 do:playersprites=0 do:gr_fxaa=0 "
       "do:crosshair=0 do:viewsize=12 do:pause wait:9 do:cls do:screenshot wait:4 do:cls do:screenshot do:splats=0 wait:4 do:cls do:screenshot "
       "do:gr_fxaa=1 wait:4 do:cls do:screenshot", ["-warp", "1", "1", "-nomonsters"], [facing])
    shots = [open(os.path.join(T, x), "rb").read()[54:] for x in sorted(os.listdir(T)) if x.endswith(".bmp")]
    if len(shots) != 4:
        dltest.fail("%d pictures, not 4" % len(shots))
    for what, a, b in ("nothing", 0, 1), ("bullet holes", 1, 2), ("FXAA", 2, 3):
        changed = sum(abs(x - y) > 12 for x, y in zip(shots[a], shots[b]))
        print("%s: %d of %d bytes" % (what, changed, len(shots[a])))
        if a == 0:
            moving = changed  # a light that blinks or so
        elif changed < 60 + 2 * moving:
            dltest.fail(what + " cannot be seen")
else:
    dltest.fail("no such case")
print("PASS")
