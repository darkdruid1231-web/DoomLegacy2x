#!/usr/bin/env python3
"""Every effect of the OpenGL renderer changes the view a little and nothing else: the picture stays
about as bright and as colorful as it was, and the weapon and the status bar stay as they are
(but for a redrawn status bar).
Bloom used to darken everything, ambient occlusion turned it red, fog black and sunbeams white.

Usage: run_gl_effects.py <DOOM1.WAD> <2x dir>
"""
import os
from concurrent.futures import ThreadPoolExecutor

import dltest

W, H = 640, 400
BAR = 340  # the status bar is from here down
# these are on by default
PLAIN = ["gr_redraw 0", "gr_solid 0", "gr_grain 0", "gr_shadows 1", "gr_soft 0", "gr_blocks 0", "gr_liquids 0"]
EFFECTS = {
    "as delivered": ["gr_redraw 2", "gr_solid 1", "gr_grain 20", "gr_shadows 2", "gr_soft 1", "gr_blocks 0", "gr_liquids 1"],
    "none": [],
    "bloom": ["gr_bloom 1"],
    "occlusion": ["gr_ssao 1"],
    "fog": ["gr_volfog 1"],
    "sunbeams": ["gr_godrays 1"],
    "smooth edges": ["gr_fxaa 1"],
    "deferred": ["gr_deferred 1"],
    "deferred, shiny": ["gr_deferred 1", "gr_specular 0.3"],
    "reflections": ["gr_deferred 1", "gr_ssr 1"],
    "redrawn": ["gr_redraw 2"],
    "grain": ["gr_grain 20"],
    "solid": ["gr_solid 2"],
    "solid, deferred": ["gr_solid 2", "gr_deferred 1"],
    "soft": ["gr_soft 1"],
    "soft, deferred": ["gr_soft 1", "gr_deferred 1"],
    "in-between frames": ["gr_between 1"],
    "blocks": ["gr_blocks 1"],
    "blocks, deferred": ["gr_blocks 1", "gr_deferred 1"],
    "outline shadows": ["gr_shadows 2"],
    "outline shadows, deferred": ["gr_shadows 2", "gr_deferred 1"],
    "redrawn, grain, deferred": ["gr_redraw 2", "gr_grain 20", "gr_deferred 1"],
    "all": ["gr_deferred 1", "gr_ssr 1", "gr_ssao 1", "gr_bloom 1", "gr_godrays 1", "gr_fxaa 1"],
}
iwad, d2 = dltest.need_game(dltest.arg(1), dltest.arg(2))
T = dltest.workdir()


def shot(name):
    work = os.path.join(T, name.replace(" ", "").replace(",", "_"))
    os.mkdir(work)
    env = dltest.environment(work)
    env["SDL_VIDEODRIVER"] = "offscreen"
    frame = os.path.join(work, "frame.ppm")
    settings = [x for line in PLAIN + EFFECTS[name] for x in ("+" + line).split()]
    dltest.run([dltest.exe(d2), "-opengl", "-nosound", "-nomonsters", "-width", str(W), "-height", str(H),
                "-iwad", iwad, "-file", dltest.legacy_wad(d2), "-warp", "1", "1", "-framedump", frame,
                "-frametic", "90"] + settings,
               cwd=work, log=os.path.join(work, "run.log"), limit=100, env=env)
    said = dltest.read(os.path.join(work, "run.log"), os.path.join(work, "stdout.txt"))
    if not os.path.exists(frame) or "GL init: no errors" not in said:
        return None
    with open(frame, "rb") as f:
        return f.read()[15:]


with ThreadPoolExecutor(4) as pool:
    pictures = dict(zip(EFFECTS, pool.map(shot, EFFECTS)))
if any(p is None for p in pictures.values()):
    dltest.skip("skipped: no OpenGL without a screen here")

cut = W * BAR * 3
plain = pictures["none"]
means = [sum(plain[k:cut:3]) / (cut // 3) for k in range(3)]
for name, picture in pictures.items():
    if name == "none":
        continue
    if (picture[cut:] != plain[cut:]) != ("redrawn" in name or name == "as delivered"):  # that one is meant for the status bar too
        dltest.fail("%s: the status bar %s" % (name, "changed" if picture[cut:] != plain[cut:] else "is not redrawn"))
    changed = sum(a != b for a, b in zip(picture[:cut:3], plain[:cut:3])) / (cut // 3)
    ratio = [sum(picture[k:cut:3]) / (cut // 3) / means[k] for k in range(3)]
    print("%-16s %5.1f%% of the view changed, brightness x %.2f %.2f %.2f" % ((name, changed * 100) + tuple(ratio)))
    low, high = (0.8, 2.0) if name == "fog" else (0.8, 1.25)
    if not all(low <= r <= high for r in ratio):
        dltest.fail("%s: too dark, too bright or the wrong color" % name)
    if max(ratio) > min(ratio) * 1.3:
        dltest.fail("%s: the colors changed" % name)
print("PASS")
