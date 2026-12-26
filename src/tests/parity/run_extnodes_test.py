#!/usr/bin/env python3
"""Maps with prebuilt extended nodes (#50) must play like the same map with normal nodes.

Builds E1M1 with ZDBSP as XNOD, ZNOD, XGLN and ZGLN (the bundled ZDBSP library, compiled by this
script), runs each headless for 200 tics and compares the state dump with the one of the stock map.

Usage: run_extnodes_test.py <DOOM1.WAD> <2x dir> <src dir>
"""
import os
import shutil
import sys

import dltest

iwad, d2, src = dltest.arg(1), dltest.arg(2), os.path.abspath(dltest.arg(3))
Z = os.path.join(src, "thirdparty", "zdbsp")
if not (os.path.isfile(iwad) and os.path.isfile(dltest.exe(d2)) and os.path.isfile(os.path.join(Z, "processor.cpp"))
        and shutil.which("g++")):
    dltest.skip("skipped: need DOOM1.WAD, the zdbsp sources and g++")
iwad = os.path.abspath(iwad)
W = dltest.workdir()


def path(name):
    return os.path.join(W, name)


sources = ["nodebuild", "nodebuild_classify_nosse2", "nodebuild_events", "nodebuild_extract", "nodebuild_gl",
           "nodebuild_utility", "processor", "processor_udmf", "sc_man", "wad", "blockmapbuilder",
           "zdbsp_library_stubs"]
build = ["g++", "-std=c++11", "-O1", "-w", "-DNDEBUG", "-DDISABLE_SSE", "-I" + Z, "-I" + os.path.join(Z, "zlib"),
         os.path.join(src, "tests", "parity", "zdbsp_ext_driver.cpp")]
build += [os.path.join(Z, name + ".cpp") for name in sources] + ["-lz", "-o", path("zdbsp")]
if dltest.run(build, log=path("cc.txt"), limit=600) != 0:
    print(dltest.read(path("cc.txt")))
    dltest.skip("skipped: zdbsp driver does not build")


def play(name, extra=()):
    out = path(name + ".txt")
    argv = [dltest.exe(d2), "-headless", "-iwad", iwad, "-file", dltest.legacy_wad(d2)] + list(extra)
    argv += ["-nosound", "-warp", "11", "-maxtics", "200", "-statedump", out]
    code = dltest.run(argv, cwd=W, limit=120, env=dltest.environment(W))
    if code != 0 or not any(x.startswith("T 200 ") for x in dltest.lines(out)):
        print("%s: rc=%d, run did not finish" % (name, code))
        sys.exit(1)
    return dltest.read(out)


base = play("base")
for kind in ("xnod", "znod", "xgln", "zgln"):
    if dltest.run([path("zdbsp"), iwad, path(kind + ".wad"), "E1M1", kind], limit=120) != 0:
        print("zdbsp failed for", kind)
        sys.exit(1)
    if play(kind, ["-file", path(kind + ".wad")]) != base:
        print(kind + ": state differs from the stock nodes")
        sys.exit(1)
print("extended nodes test passed")
