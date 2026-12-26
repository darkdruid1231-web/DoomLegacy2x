"""What the Heretic and Hexen parity scripts share (the reference is chocolate-doom)."""
import hashlib
import os
import shutil
import sys

import dltest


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


def play(work, chocolate, iwad, build_dir, tics, vanilla_args, args, cache_extra):
    """Play work/demo.wad in both engines, leaving work/ref.txt and work/s2.txt."""
    ref = os.path.join(work, "ref.txt")
    # REF_CACHE=<dir> keeps the vanilla dump of a demo, keyed by the demo and the chocolate binary:
    # a repeat run (after a 2.x change only) skips the slow vanilla run
    cache, cached = os.environ.get("REF_CACHE", ""), ""
    if cache:
        os.makedirs(cache, exist_ok=True)
        with open(os.path.join(work, "demo.wad"), "rb") as f:
            data = f.read()
        stat = os.stat(chocolate)
        data += ("%d %d\n%s\n" % (stat.st_size, int(stat.st_mtime), cache_extra)).encode()
        cached = os.path.join(os.path.abspath(cache), hashlib.sha256(data).hexdigest()[:32] + ".txt")
    if cached and os.path.isfile(cached) and os.path.getsize(cached):
        shutil.copyfile(cached, ref)
    else:
        dltest.run(fixed_layout() + [chocolate, "-iwad", iwad, "-file", os.path.join(work, "demo.wad"), "-nosound",
                                     "-nomusic"] + vanilla_args + ["-timedemo", "XDEMO"],
                   cwd=work, limit=240, env=dltest.environment(work, HX_DUMP=ref))
        if cached and dltest.read(ref):
            shutil.copyfile(ref, cached)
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
