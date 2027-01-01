"""What the Heretic and Hexen parity scripts share (the reference is chocolate-doom).

The Heretic comparisons of the first episode also have recordings (recorded/heretic-*.tar.xz): what
chocolate-heretic wrote when it played the demo once with the shareware Heretic 1.2.  With
DL_CHOCOLATE_HERETIC set it runs again instead, and DL_1X_RECORD=1 then saves what it wrote.
"""
import hashlib
import os
import shutil
import sys

import dltest
import ref1x

SHAREWARE = "b4c50ca9bea07f7c35250a1a11906091971c05ae"  # HERETIC1.WAD 1.2


def fixed_layout():
    """Vanilla reads freed memory in places; a fixed address layout keeps the reference run
    repeatable."""
    return [shutil.which("setarch"), "-R"] if shutil.which("setarch") else []


def inputs(wad_variable, chocolate_variable, build_dir):
    """Skip unless the commercial IWAD, chocolate-doom and the 2.x build are there."""
    iwad = os.environ.get(wad_variable, "")
    chocolate = os.environ.get(chocolate_variable, "")
    if not (os.path.isfile(iwad) and os.path.isfile(chocolate) and os.path.isfile(dltest.exe(build_dir))
            and os.path.isfile(dltest.legacy_wad(build_dir))):
        dltest.skip("skipped: set %s and %s" % (wad_variable, chocolate_variable))
    return os.path.abspath(iwad), os.path.abspath(chocolate), os.path.abspath(build_dir)


def heretic_inputs(build_dir):
    """Skip unless an IWAD and the 2.x build are there; returns (iwad, chocolate-heretic or RECORDED, 2x dir)."""
    shareware = os.path.join(build_dir, "shareware", "HERETIC1.WAD")  # from get_test_data.sh
    chocolate = os.environ.get("DL_CHOCOLATE_HERETIC", "")
    if chocolate and not os.path.isfile(chocolate):
        dltest.skip("skipped: no file %s (DL_CHOCOLATE_HERETIC)" % chocolate)
    iwad, build_dir = dltest.need_game(os.environ.get("DL_HERETIC_WAD") or shareware, build_dir,
                                       "skipped: no Heretic IWAD (DL_HERETIC_WAD or get_test_data.sh) or binary")
    return iwad, os.path.abspath(chocolate) if chocolate else ref1x.RECORDED, build_dir


def is_shareware(iwad):
    return ref1x.sha1(iwad) == SHAREWARE


def reference(work, chocolate, iwad, arguments, recording="", cache_extra=""):
    """What chocolate writes to work/ref.txt when it plays <arguments>: run it, or unpack the <recording>."""
    ref = os.path.join(work, "ref.txt")
    about = {"iwad": ref1x.sha1(iwad), "recipe": ref1x.recipe(arguments, work, {})}
    if not ref1x.live(chocolate):
        ref1x.restore(recording, about, [ref])
        return
    # REF_CACHE=<dir> keeps the vanilla dump of a demo, keyed by the demo and the chocolate binary:
    # a repeat run (after a 2.x change only) skips the slow vanilla run
    cache, cached = os.environ.get("REF_CACHE", ""), ""
    if cache and cache_extra:
        os.makedirs(cache, exist_ok=True)
        with open(os.path.join(work, "demo.wad"), "rb") as f:
            data = f.read()
        stat = os.stat(chocolate)
        data += ("%d %d\n%s\n" % (stat.st_size, int(stat.st_mtime), cache_extra)).encode()
        cached = os.path.join(os.path.abspath(cache), hashlib.sha256(data).hexdigest()[:32] + ".txt")
    if cached and os.path.isfile(cached) and os.path.getsize(cached):
        shutil.copyfile(cached, ref)
    else:
        dltest.run(fixed_layout() + [chocolate, "-iwad", iwad, "-nosound", "-nomusic"] + arguments,
                   cwd=work, limit=240, env=dltest.environment(work, HX_DUMP=ref))
        if cached and dltest.read(ref):
            shutil.copyfile(ref, cached)
    if recording and os.environ.get("DL_1X_RECORD") and dltest.read(ref):
        # compare_raven_dump.py does not look at the monsters, which are most of the dump
        short = os.path.join(dltest.workdir(), "ref.txt")
        with open(ref) as dump, open(short, "w", newline="\n") as to:
            to.writelines(line for line in dump if line.startswith("P ") or line.endswith(" player\n"))
        ref1x.save(recording, about, [short])


def play(work, chocolate, iwad, build_dir, tics, vanilla_args, args, cache_extra, recording=""):
    """Play work/demo.wad in both engines, leaving work/ref.txt and work/s2.txt."""
    reference(work, chocolate, iwad, ["-file", "demo.wad"] + vanilla_args + ["-timedemo", "XDEMO"], recording,
              cache_extra)
    dltest.run([dltest.exe(build_dir), "-headless", "-nosound", "-iwad", iwad, "-file", dltest.legacy_wad(build_dir),
                "-file", os.path.join(work, "demo.wad"), "-maxtics", tics + 50, "-statedump", "s2.txt"] + args
               + ["-playdemo", "XDEMO"], cwd=work, limit=240,
               env=dltest.environment(work, headless=False, DL_DUMP_SHOOTABLE=1))


def compare(work, ref, **env):
    """compare_raven_dump.py on work/s2.txt and <ref>; exits with its result."""
    if not dltest.read(ref):
        dltest.fail("no reference dump")
    if not dltest.read(os.path.join(work, "s2.txt")):
        dltest.fail("no 2.x dump")
    command = [sys.executable, "-I", os.path.join(dltest.HERE, "compare_raven_dump.py"),
               os.path.join(work, "s2.txt"), ref]
    code, said = dltest.output(command, env=dict(os.environ, **env))
    print(said, end="")
    sys.exit(code)


def generate(script, *args):
    code, said = dltest.output([sys.executable, "-I", os.path.join(dltest.HERE, script)] + [str(a) for a in args])
    print(said, end="")
    if code != 0:
        sys.exit(1)
