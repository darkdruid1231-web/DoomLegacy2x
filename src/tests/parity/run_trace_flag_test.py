#!/usr/bin/env python3
"""The -tracedemo flag is parsed at startup, before the IWAD check, and stays silent when it is
absent.  No map is loaded: a missing -iwad exits as soon as the flag has been recorded.

Usage: run_trace_flag_test.py <doomlegacy>
"""
import os

import dltest

binary = os.path.abspath(dltest.arg(1))
if not os.path.isfile(binary):
    dltest.skip("skipped: doomlegacy binary")
T = dltest.workdir()


def path(name):
    return os.path.join(T, name)


def run(args, **env):
    argv = [binary, "-headless", "-nosound"] + args + ["-iwad", path("missing.wad")]
    dltest.run(argv, cwd=T, limit=60, env=dltest.environment(T, **env))


def header(name):
    return (dltest.lines(path(name)) or [""])[0]


# Disabled: naming a file without a window must not create it.
run(["-tracefile", path("off.txt")])
if os.path.exists(path("off.txt")):
    dltest.fail("trace file created while disabled")

run(["-tracedemo", "4:9", "-tracefile", path("trace.txt"), "-tracemonsters"])
if "# parity-trace 4:9 monsters=1" not in header("trace.txt"):
    dltest.fail("trace header '%s'" % header("trace.txt"))

# Environment switches, same window language as the 1x DL_* dump vars.
run([], DL_TRACEDDEMO="2:3", DL_TRACEFILE=path("env.txt"), DL_TRACEMONSTERS="1")
if "# parity-trace 2:3 monsters=1" not in header("env.txt"):
    dltest.fail("env trace header '%s'" % header("env.txt"))

print("trace flag ok")
