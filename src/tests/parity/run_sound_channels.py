#!/usr/bin/env python3
"""A sound that has come to its end gives its channel back.  When the ended ones were kept,
going through the menu used them all up and the player's gun was silent.  Up to 64 play at once.

Usage: run_sound_channels.py <DOOM1.WAD> <2x dir>
"""
import os
import struct

import dltest

MOVES = 24
iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()
# not -headless: that never looks after the sounds
keys = ("wait:20 pad:1:on wait:5 pad:1:a wait:5 pad:1:start wait:10 " + "pad:1:dpdown wait:6 " * MOVES +
        "pad:1:start wait:10 pad:1:rt:32767 wait:60 quit")
argv = [dltest.exe(d2), "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-warp", "1", "1",
        "-keys", keys, "+openaldebug", "1"]
code = dltest.run(argv, cwd=T, log=os.path.join(T, "run.log"), limit=90,
                  env=dltest.environment(T, ALSOFT_DRIVERS="null"))
said = dltest.read(os.path.join(T, "run.log"), os.path.join(T, "stdout.txt"))
if "Using OpenAL audio provider" not in said:
    dltest.skip("skipped: no OpenAL")
if code != 0:
    dltest.fail("the game exited with %d\n%s" % (code, said[-3000:]))
started = said.count("OpenAL: Sound:")
# the menu alone makes MOVES; the shots come on top
if started < MOVES + 3:
    dltest.fail("only %d sounds were started" % started)
print("%d sounds started" % started)

# more than 32 at once: the sound of moving through the menu lasts 20 seconds here
MANY = 45
sound = struct.pack("<HHHH", 3, 11025, 0xffff, 0) + b"\x80\x90" * 110250
wad = struct.pack("<4sii", b"PWAD", 2, 12 + 2 * len(sound)) + sound * 2
wad += b"".join(struct.pack("<ii8s", 12 + n * len(sound), len(sound), name)
                for n, name in enumerate((b"DSPSTOP", b"DSSTNMOV")))
dltest.write(os.path.join(T, "long.wad"), wad)
many = os.path.join(T, "many")
os.makedirs(many)
code = dltest.run([dltest.exe(d2), "-iwad", iwad, "-file", dltest.legacy_wad(d2), os.path.join(T, "long.wad"),
                   "-warp", "1", "1", "-keys", "wait:20 pad:1:on wait:5 pad:1:a wait:5 pad:1:start wait:10 " +
                   "pad:1:dpdown wait:3 " * MANY + "quit", "+openaldebug", "1"], cwd=many,
                  log=os.path.join(many, "run.log"), limit=90,
                  env=dltest.environment(many, ALSOFT_DRIVERS="null"))
said = dltest.read(os.path.join(many, "run.log"), os.path.join(many, "stdout.txt"))
playing = said.count("OpenAL: Source state: 4114")
if code != 0 or playing < MANY:
    dltest.fail("the game exited with %d, %d of %d sounds played at once" % (code, playing, MANY))
print("%d sounds at once" % playing)

# 16 was the default once: saved by such a game it becomes 64, but a choice made since then stays
started = []
for name, lines, due in (("old", 'snd_channels "16"\n', "64"),
                         ("chosen", 'snd_channels "16"\nsnd_channels_upgraded "On"\n', "16"),
                         ("other", 'snd_channels "32"\n', "32")):
    home = os.path.join(T, name)
    os.makedirs(home)
    config = os.path.join(home, "config.cfg")
    dltest.write(config, lines)
    started.append((name, due, config, dltest.Game(
        [dltest.exe(d2), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-config", config,
         "-keys", "wait:20 quit"], cwd=home, log=os.path.join(home, "run.log"), limit=90,
        env=dltest.environment(home))))
for name, due, config, game in started:
    code = game.wait()
    saved = [x for x in dltest.lines(config) if x.startswith("snd_channels ")]
    if code != 0 or saved != ['snd_channels "%s"' % due]:
        dltest.fail("%s settings: the game exited with %d and saved %s, not %s" % (name, code, saved, due))
print("saved settings are taken over")
