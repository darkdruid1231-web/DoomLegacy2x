"""Running a Doom Legacy 1.48.18 reference build (ref1x.patch) next to headless 2.x."""
import os

import dltest


def env(**extra):
    """1.x opens a window: it needs an X server ($DISPLAY, or Xvfb at :77)."""
    e = dltest.environment(headless=False, SDL_AUDIODRIVER="dummy", **extra)
    e.setdefault("XDG_RUNTIME_DIR", "/tmp")
    if not e.get("DISPLAY"):
        e["DISPLAY"] = ":77"
    return e


def need(iwad, build_dir):
    """Skip unless DL_1X_DIR, the IWAD and the 2.x build are there; returns (iwad, 1x dir, 2x dir)."""
    d1 = os.environ.get("DL_1X_DIR", "")
    if not (d1 and os.path.isfile(dltest.exe(d1)) and os.path.isfile(iwad) and os.path.isfile(dltest.exe(build_dir))
            and os.path.isfile(dltest.legacy_wad(build_dir))):
        dltest.skip("skipped: set DL_1X_DIR and provide DOOM1.WAD")
    return os.path.abspath(iwad), os.path.abspath(d1), os.path.abspath(build_dir)


def need_hook(d1, hook):
    """Skip when the 1x binary was not built with this ref1x.patch environment hook."""
    try:
        blob = open(dltest.exe(d1), "rb").read()
    except OSError:
        dltest.skip("skipped: cannot read 1x binary")
    if hook.encode("ascii") not in blob:
        dltest.skip("skipped: 1x binary has no %s hook (rebuild with ref1x.patch); see src/docs/REMAINING_GAPS.md" % hook)


def empty_config(work):
    path = os.path.join(work, "x.cfg")
    dltest.write(path, "")
    return path
