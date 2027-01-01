"""What Doom Legacy 1.48.18 does, to compare headless 2.x with.

The comparisons use recordings (recorded/*.tar.xz): what 1.x wrote when it ran the test once.  With
DL_1X_DIR set to a reference build (ref1x.patch, see README.md) 1.x runs again instead, and
DL_1X_RECORD=1 then saves what it wrote as the new recording.
"""
import hashlib
import io
import json
import os
import shutil
import tarfile

import dltest

RECORDINGS = os.path.join(dltest.HERE, "recorded")
RECORDED = "recorded"      # stands for the 1.x directory when there is none
LEGACY = "<1x legacy.wad>"  # in the arguments of play(): the legacy.wad of the 1.x build
SHAREWARE = "5b2e249b9c5133ec987b3ea77596381dc0d6bc1d"  # DOOM1.WAD 1.9


def env(**extra):
    """1.x opens a window: it needs an X server ($DISPLAY, or Xvfb at :77)."""
    e = dltest.environment(headless=False, SDL_AUDIODRIVER="dummy", **extra)
    e.setdefault("XDG_RUNTIME_DIR", "/tmp")
    if not e.get("DISPLAY"):
        e["DISPLAY"] = ":77"
    return e


def sha1(path):
    with open(path, "rb") as f:
        return hashlib.sha1(f.read()).hexdigest()


def live(d1):
    return d1 != RECORDED


def find_iwad(iwad):
    """Freedoom is the DOOM1.WAD of most tests; these need the shareware one, which
    get_test_data.sh puts into shareware/ beside it."""
    shareware = os.path.join(os.path.dirname(os.path.abspath(iwad)), "shareware", "DOOM1.WAD")
    if os.path.basename(iwad) == "DOOM1.WAD" and os.path.isfile(shareware):
        if not os.path.isfile(iwad) or sha1(iwad) != SHAREWARE:
            return shareware
    return os.path.abspath(iwad)


def need(iwad, build_dir):
    """Skip unless the IWAD and the 2.x build are there; returns (iwad, 1x dir or RECORDED, 2x dir)."""
    iwad, build_dir = dltest.need_game(find_iwad(iwad), build_dir)
    d1 = os.environ.get("DL_1X_DIR", "")
    if not d1:
        return iwad, RECORDED, build_dir
    if not (os.path.isfile(dltest.exe(d1)) and os.path.isfile(dltest.legacy_wad(d1))):
        dltest.skip("skipped: no doomlegacy and legacy.wad in DL_1X_DIR")
    return iwad, os.path.abspath(d1), build_dir


def directories():
    """The arguments <iwad> <1x dir> <2x dir> of a run_*_compare.py."""
    iwad, d1, d2 = [dltest.arg(i) for i in (1, 2, 3)]
    return os.path.abspath(iwad), os.path.abspath(d1) if live(d1) else d1, os.path.abspath(d2)


def need_hook(d1, hook):
    """Skip when the 1x binary was not built with this ref1x.patch environment hook."""
    if not live(d1):
        return
    try:
        blob = open(dltest.exe(d1), "rb").read()
    except OSError:
        dltest.skip("skipped: cannot read 1x binary")
    if hook.encode("ascii") not in blob:
        dltest.skip("skipped: 1x binary has no %s hook (rebuild with ref1x.patch); see src/docs/REMAINING_GAPS.md" % hook)


def recipe(argv, cwd, hooks):
    """All that decides what 1.x writes, with each file by its contents and not its name."""
    parts = []
    for a in [str(a) for a in argv]:
        found = [path for path in (os.path.join(cwd, a), os.path.join(cwd, a + ".lmp")) if os.path.isfile(path)]
        parts.append("file " + sha1(found[0]) if found else a)
    parts += ["%s=%s" % item for item in sorted(hooks.items())]
    return hashlib.sha1("\n".join(parts).encode("utf-8")).hexdigest()


def save(name, about, files):
    """Write recorded/<name>.tar.xz: the same bytes for the same contents."""
    os.makedirs(RECORDINGS, exist_ok=True)
    with tarfile.open(os.path.join(RECORDINGS, name + ".tar.xz"), "w:xz", preset=9) as tar:
        entries = [("about.json", json.dumps(about, indent=1, sort_keys=True).encode("utf-8"))]
        for path in files:
            with open(path, "rb") as f:
                entries.append((os.path.basename(path), f.read()))
        for entry, data in entries:
            info = tarfile.TarInfo(entry)
            info.size = len(data)
            tar.addfile(info, io.BytesIO(data))


def restore(name, about, files):
    """Put the files of a recording where 1.x would have written them."""
    path = os.path.join(RECORDINGS, name + ".tar.xz")
    if not os.path.isfile(path):
        dltest.skip("skipped: no recording %s, and no reference build to run" % name)
    with tarfile.open(path, "r:xz") as tar:
        known = json.load(tar.extractfile("about.json"))
        if known["iwad"] != about["iwad"]:
            dltest.skip("skipped: %s was recorded with another IWAD (sha1 %s)" % (name, known["iwad"]))
        if known["recipe"] != about["recipe"]:
            dltest.fail("the test is not the one that %s was recorded with: record it again (README.md)" % name)
        for path in files:
            with open(path, "wb") as to:
                shutil.copyfileobj(tar.extractfile(os.path.basename(path)), to)


def play(name, d1, iwad, argv, cwd, limit, files=(), hooks=None, outputs=None):
    """Run 1.x on <iwad> with <argv>, or bring back what it wrote when the recording <name> was made.

    <outputs> maps an environment hook of ref1x.patch to the file it writes, <hooks> has the other
    hooks, <files> what 1.x writes besides.  <cwd> is where the files named in <argv> are."""
    hooks = {key: str(value) for key, value in (hooks or {}).items()}
    outputs = outputs or {}
    written = list(outputs.values()) + list(files)
    about = {"iwad": sha1(iwad), "recipe": recipe(argv, cwd, hooks)}
    if not live(d1):
        restore(name, about, written)
        return
    command = [dltest.exe(d1), "-iwad", iwad] + [dltest.legacy_wad(d1) if a == LEGACY else a for a in argv]
    dltest.run(command, cwd=cwd, limit=limit, env=env(**hooks, **outputs))
    if os.environ.get("DL_1X_RECORD") and all(os.path.isfile(path) for path in written):
        save(name, about, written)


def empty_config(work):
    path = os.path.join(work, "x.cfg")
    dltest.write(path, "")
    return path
