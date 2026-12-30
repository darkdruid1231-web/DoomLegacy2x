#!/usr/bin/env python3
"""The game finds its files when it is started from somewhere else.

usage: run_find_files.py DOOM1.WAD BUILD_DIR

The program and legacy.wad are put in one directory, the game is started in another.
  beside   legacy.wad is taken from beside the program
  appimage the IWAD is taken from beside the AppImage ($APPIMAGE names it)
  logs     nothing is left where the game is started: stdout.txt and stderr.txt go to its own folder
  no iwad  the error is printed where the game was started, not only in stderr.txt
"""

import os
import shutil

import dltest

iwad, build = dltest.need_game(dltest.arg(1), dltest.arg(2))
root = dltest.workdir()


def folder(name):
    path = os.path.join(root, name)
    os.makedirs(path, exist_ok=True)
    return path


program = folder("program")
shutil.copy(dltest.exe(build), program)
shutil.copy(dltest.legacy_wad(build), program)
# the libraries a Windows build keeps beside itself
for name in os.listdir(build):
    if name.lower().endswith(".dll"):
        shutil.copy(os.path.join(build, name), program)


def play(case, cwd, args, **env):
    """Play a few tics of E1M1 and fail unless they were played."""
    dump = os.path.join(cwd, "dump.txt")
    code, said = dltest.output(
        [dltest.exe(program), "-headless", "-nosound", "-warp", "1", "1", "-maxtics", "5",
         "-statedump", dump] + args,
        cwd=cwd, limit=60, env=dltest.environment(folder("home"), **env))
    if code != 0 or not dltest.blocks(dump):
        print(said[-2000:])
        for log in ("stdout.txt", "stderr.txt"):
            dltest.tail(os.path.join(cwd, log))
        dltest.fail("%s: the game did not start (exit %d)" % (case, code))
    print("ok:", case)


beside = folder("beside")
shutil.copy(iwad, os.path.join(beside, "doom1.wad"))
play("beside", beside, [])

# no IWAD where it is started: it is next to the AppImage
apps = folder("apps")
shutil.copy(iwad, os.path.join(apps, "doom1.wad"))
play("appimage", folder("elsewhere"), [], APPIMAGE=os.path.join(apps, "DoomLegacy.AppImage"))

# somebody playing, not a test
env = dltest.environment(folder("player"))
del env["LEGACY_LOGDIR"]
start = folder("start")
dltest.output([dltest.exe(program), "-headless", "-nosound", "-iwad", iwad, "-warp", "1", "1", "-maxtics", "5"],
              cwd=start, limit=60, env=env)
logs = {name: os.path.join(where, name) for where, _, names in os.walk(folder("player")) for name in names}
if os.listdir(start) or not {"stdout.txt", "stderr.txt"} <= set(logs) or "E1M1" not in dltest.read(logs["stdout.txt"]):
    dltest.fail("logs: %s where it was started, %s at home" % (os.listdir(start), sorted(logs)))
print("ok: logs")

code, said = dltest.output([dltest.exe(program), "-headless", "-nosound"], cwd=folder("noiwad"), limit=60,
                           env=dltest.environment(folder("home")))
if code in (0, 124) or "Main IWAD file not found" not in said:
    dltest.fail("no iwad: exit %d, said: %s" % (code, said[-2000:]))
print("ok: no iwad")
