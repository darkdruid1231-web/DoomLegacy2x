#!/usr/bin/env python3
"""Drawing between tics (software renderer).

-interpfrac P draws the frame dump P percent of the way from the tic before to the tic asked for.
Half way must look like neither, all the way must be the ordinary frame, and drawing must not
change the game.

usage: run_interp.py <DOOM1.WAD> <build dir>
"""
import os

import dltest

TIC = 139  # demo1: the player is running, in Freedoom (which CI has) as well as in the Doom shareware


def main():
    iwad, build = dltest.arg(1), dltest.arg(2)
    dltest.need_game(iwad, build)
    work = dltest.workdir()

    def shot(name, tic, extra=()):
        frame = os.path.join(work, name + ".ppm")
        dump = os.path.join(work, name + ".txt")
        dltest.run([dltest.exe(build), "-headless", "-width", "640", "-height", "400",
                    "-iwad", iwad, "-file", dltest.legacy_wad(build), "-playdemo", "demo1",
                    "-framedump", frame, "-frametic", str(tic), "-statedump", dump] + list(extra),
                   cwd=work, limit=90, env=dltest.environment(home=os.path.join(work, name)))
        if not os.path.exists(frame):
            dltest.fail("%s: no frame" % name)
        with open(frame, "rb") as f:
            picture = f.read()
        return picture, dltest.blocks(dump)

    # the software renderer has these settings too, not only OpenGL
    script = os.path.join(work, "ask.cfg")
    dltest.write(script, "smoothmotion\nfpslimit\n")

    def ask(home, deck, values):
        dltest.output([dltest.exe(build), "-headless", "-iwad", iwad, "-file", dltest.legacy_wad(build),
                       "-warp", "1", "1", "-maxtics", "5", "+exec", script],
                      cwd=work, limit=60, env=dltest.environment(home=os.path.join(work, home), SteamDeck=deck))
        said = dltest.read(os.path.join(work, "stdout.txt"))
        for name, value in values:
            if '"%s" is "%s"' % (name, value) not in said:
                dltest.fail("%s is not %s (SteamDeck=%s)" % (name, value, deck))

    # Smooth motion is on by default.  "Off" was the default once: saved by such a game it is
    # switched on, but a choice made since then stays.
    ask("ask", 0, (("smoothmotion", "On"), ("fpslimit", "Uncapped")))
    for home, saved, due in (("old", 'smoothmotion "Off"\n', "On"),
                             ("chosen", 'smoothmotion "Off"\nsmoothmotion_upgraded "On"\n', "Off")):
        os.makedirs(os.path.join(work, home, "legacy"))
        for name in ("config.cfg", "glconfig.cfg"):
            dltest.write(os.path.join(work, home, "legacy", name), saved)
        ask(home, 0, (("smoothmotion", due),))

    before, _ = shot("before", TIC - 1)
    plain, plain_state = shot("plain", TIC)
    half, half_state = shot("half", TIC, ["-interpfrac", "50"])
    whole, _ = shot("whole", TIC, ["-interpfrac", "100"])

    if whole != plain:
        dltest.fail("all the way is not the ordinary frame")
    if half == plain or half == before:
        dltest.fail("half way looks like one of the two tics")
    if not plain_state or half_state != plain_state:
        dltest.fail("drawing between tics changed the game")
    print("PASS")


if __name__ == "__main__":
    main()
