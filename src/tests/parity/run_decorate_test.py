#!/usr/bin/env python3
"""DECORATE in the style of ZDoom, as Chex Quest 3 has: new monsters, missiles and items.

Usage: run_decorate_test.py <DOOM1.WAD> <2x dir>

The things of E1M1 are replaced by the ones of each case, in front of the player.
"""
import math
import os
import re
import struct
import sys

import dltest

iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
with open(iwad, "rb") as f:
    data = f.read()
count, at = struct.unpack("<ii", data[4:12])
table = [struct.unpack("<ii8s", data[at + 16 * i:at + 16 * i + 16]) for i in range(count)]
first = [n.rstrip(b"\0") for _, _, n in table].index(b"E1M1")
lumps = [(n.rstrip(b"\0").decode(), data[p:p + s]) for p, s, n in table[first + 1:first + 11]]
# many maps of ZDoom have no table of who can see whom: then everybody may
lumps = [(n, b"" if n == "REJECT" else x) for n, x in lumps]
START = next(t for t in struct.iter_unpack("<5h", dict(lumps)["THINGS"]) if t[3] == 1)

DECORATE = '''
#include "nothing"
/* actor Commented 9100 { Health 1 } */
ACTOR StrongImp replaces DoomImp
{
	Game Doom
	Health 77 // not 60
	Radius 20 Height 56
	Monster
	+FLOORCLIP +DONTGIB +NOSUCHFLAG
	NoSuchProperty "}", 5
	States
	{
	Spawn:
		TROO A -1
		Stop
	}
}

ACTOR Broken : NoSuchParent 9109
{
	Health
	States
	{
	Spawn:
		TROO
		TROO A -1 A_NoSuchAction(1, "(")
		Goto Nowhere
	}
}

ACTOR Puncher 9101
{
	Health 500
	Radius 20
	Height 56
	Speed 0
	Monster
	Obituary "%o met 100% of $5."
	States
	{
	Spawn:
		TROO A 1 A_Look
		Loop
	See:
	Missile:
		Goto Melee+1
	Melee:
		TROO A 0
		TROO B 5 bright A_FaceTarget
		TROO "C" 5 A_CustomMeleeAttack(random[x](7,7)*3, "no/sound", "", "Flem")
	Rest:
		TROO D 4
		TROO E 5000
		Wait
	}
}

ACTOR KillingPuncher : Puncher 9102
{
	States
	{
	See:
	Melee:
		TROO A 0
		TROO B 5
		TROO C 5 A_CustomMeleeAttack(900)
		goto Rest
	}
}

ACTOR Thrower : Puncher 9103
{
	States
	{
	See: // the one of the parent goes on to the parent's Melee
	Missile:
	Melee:
		TROO E 6 A_FaceTarget
		TROO G 6 A_CustomMissile("GreenBall", 32)
		Goto Rest
	}
}

ACTOR Target 9104 { Health 400 Radius 20 Height 56 Monster States { Spawn: TROO A -1 Stop } }
ACTOR GreenTarget : Target 9105 { DamageFactor "Flem", 0.0 }

ACTOR GreenBall
{
	Radius 6
	Height 8
	Speed 20
	FastSpeed 40
	Damage 3
	Projectile
	DamageType Flem
	States
	{
	Spawn:
		BAL1 AB 4
		Loop
	Death:
		BAL1 CDE 6
		Stop
	}
}

actor Goggles : Infrared 2045
{
	inventory.pickupmessage "$GOT_IT"
}

ACTOR NotHere 9106 { Game Heretic Health 1 States { Spawn: TROO A -1 Stop } }
ACTOR LastOne 9107 { Health 33 Monster States { Spawn: ZZZZ A -1 Stop } }
'''

LANGUAGE = '[enu default]\nGOT_IT = "You have 100% of the goggles";\n'


def play(name, things, tics=100, extra=(), mapinfo=""):
    """Things: (editor number, distance in front of the player). Returns the monsters tic by tic and what was said."""
    x, y, angle, _, _ = START
    turn = math.radians(angle)
    out = [START[:4] + (7,)]
    for number, far in things:
        thing = (round(x + far * math.cos(turn)), round(y + far * math.sin(turn)), (angle + 180) % 360, number, 7)
        out.insert(0 if number == 1 else len(out), thing)  # the player gets the last start
    work = os.path.join(T, name)
    os.makedirs(work, exist_ok=True)
    pwad = os.path.join(work, "z.wad")
    new = dict(lumps, THINGS=b"".join(struct.pack("<5h", *t) for t in out))
    dltest.wad(pwad, [("E1M1", b"")] + [(n, new[n]) for n, _ in lumps] +
               [("DECORATE", DECORATE.replace("\n", "\r\n")), ("LANGUAGE", LANGUAGE)] + ([("MAPINFO", mapinfo)] if mapinfo else []))
    log, dump = os.path.join(work, "run.log"), os.path.join(work, "dump%d.txt" % len(extra))
    if dltest.run([dltest.exe(d2), "-headless", "-iwad", iwad, "-file", dltest.legacy_wad(d2), pwad, "-nosound",
                   "-warp", "11", "-skill", "3", "-statedump", dump, "-maxtics", str(tics), *extra], cwd=work, log=log,
                  limit=30, env=dltest.environment(work)) != 0:
        print("%s: the run failed" % name)
        dltest.tail(log)
        sys.exit(1)
    return dltest.blocks(dump), dltest.read(log, os.path.join(work, "stdout.txt"))


def health(blocks, number):
    """What the thing with this number has left at the end."""
    found = re.findall(r"^M %d .* (-?\d+)$" % number, blocks[-1], re.M)
    return int(found[0]) if found else None


def expect(what, good, blocks, said):
    print("%s: %s" % (what, "yes" if good else "NO"))
    if not good:
        print("".join(blocks[-1:]) + "\n".join(said.splitlines()[-60:]))
        sys.exit(1)


b, said = play("kinds", [(3001, 100), (9104, 160), (9107, 220), (9106, 280)])
expect("an actor replaces the one of the game", health(b, 3001) == 77, b, said)
expect("a new number works, all on one line too", health(b, 9104) == 400, b, said)
expect("a bad actor does not stop the ones after it, nor does a missing picture", health(b, 9107) == 33, b, said)
expect("an actor of another game stays out", "Unknown DoomEdNum 9106" in said, b, said)
expect("what is not supported is named", all(re.search("not supported: .*" + w, said) for w in
                                             ("NOSUCHFLAG", "NoSuchProperty", "A_NoSuchAction")), b, said)

b, said = play("punch", [(9101, 50)])
expect("A_CustomMeleeAttack takes 7 * 3 once", health(b, 1) == 100 - 21, b, said)
b, said = play("death", [(9102, 50)])
expect("the obituary names the player", re.search(r"\S+ met 100% of \$5\.", said) and "%o" not in said, b, said)

b, said = play("throw", [(9103, 260)])
lost = 100 - health(b, 1)
expect("A_CustomMissile hits the player", 3 <= lost <= 24 and lost % 3 == 0, b, said)
b, said = play("other", [(9103, 260), (9104, 130)])
expect("and what stands in its way", 3 <= 400 - health(b, 9104) <= 24 and health(b, 1) == 100, b, said)
b, said = play("immune", [(9103, 260), (9105, 130)])
expect("but not what its kind of damage cannot hurt", health(b, 9105) == 400 and health(b, 1) == 100, b, said)

b, said = play("peace", [(9103, 260), (9104, 130)], mapinfo="map E1M1 lookup NONE\nnoinfighting\n")
expect("nor one of its own side where MAPINFO says noinfighting", health(b, 9104) == 400 and health(b, 1) == 100, b, said)
b, said = play("tally", [], 50, ("-attic", "30", "exitlevel"), "map E1M1 lookup NONE\nnext E1M2\ncluster 1\nnointermission\nmap E1M2 lookup NONE\ncluster 1\n")
expect("nointermission goes straight to the next level", "D_INTER" not in said and "Loading map E1M2" in said, b, said)

b, said = play("item", [(2045, 60)], 300, ("-keys", "wait:40 pad:1:on wait:5 pad:1:a wait:5 pad:1:ly:-32767 wait:60 pad:1:ly:0"))
expect("an item has its own message", "You have 100% of the goggles" in said, b, said)

saved, _ = play("save", [(9103, 260), (9101, 130)], 120, ("-netpace", "3", "-attic", "30", "save 1 test"))
loaded, said = play("save", [(9103, 260), (9101, 130)], 80, ("-loadgame", "1"))
expect("a loaded game goes on in the same states", len(loaded) >= 80 and loaded[:80] == saved[30:110], loaded, said)

# Another start of player 1 leaves a doll there: what happens to it happens to the player, also after loading
DOLL = [(1, 130), (9103, 260)]
saved, said = play("doll", DOLL, 120, ("-netpace", "3", "-attic", "2", "save 1 test"))
left = sorted(int(n) for n in re.findall(r"^M 1 .* (\d+)$", saved[-1], re.M))
expect("a hit on the player's doll hurts the player", len(left) == 2 and 76 <= left[0] <= 97, saved, said)
loaded, said = play("doll", DOLL, 110, ("-loadgame", "1"))
expect("and in a loaded game too", len(loaded) >= 100 and loaded[:100] == saved[2:102], loaded, said)
print("PASS")
