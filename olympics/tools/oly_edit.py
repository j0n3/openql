#!/usr/bin/env python3
"""oly_edit.py - edit.py (the showcase EDL renderer) plus a "png" overlay for the Olympics film.

  oly_edit.py plan|render|stems  EDL.json [edit.py options]

Same EDL format as titan/edit/README.md. Extra overlay type:
  {"type": "png", "src": "<dir>/cap-longjump.png", "clip": "02a", "at": 0.6, "dur": 4.5,
   "slide": "left"|"up"|"none" (default left), "fade_in": 0.25, "fade_out": 0.3, "dim": 0.0, "dy": 0}
The PNG is a full 2560x1440 RGBA frame (olympics/comp/olygfx.py). It eases in (alpha + a 48 px slide)
and fades out at t1. "dim" darkens the picture under it (0..1, follows the same alpha) - for title/end cards.
"dy" moves the graphic vertically in pixels (negative = up): lifts a caption clear of the game HUD on
first-person clips.
EDIT_PY overrides the path of edit.py (default /home/j0n3/showcase/tools/edit.py).
"""
import importlib.util
import os
import sys

import numpy as np
from PIL import Image

EDIT_PY = os.environ.get("EDIT_PY", "/home/j0n3/showcase/tools/edit.py")
spec = importlib.util.spec_from_file_location("edit", EDIT_PY)
edit = importlib.util.module_from_spec(spec)
sys.modules["edit"] = edit
spec.loader.exec_module(edit)
sc, FPS = edit.sc, edit.FPS


def ease_out(x):
    x = min(max(x, 0.0), 1.0)
    return 1 - (1 - x) ** 3


class PngOverlay:
    def __init__(self, o):
        self.o = o
        src = o["src"]   # absolute path (overlays are not expanded by edit.py)
        im = Image.open(src).convert("RGBA")
        if im.size != (edit.W, edit.H):
            raise SystemExit(f"png overlay {src}: {im.size}, want {edit.W}x{edit.H}")
        a = np.asarray(im)
        ys, xs = np.nonzero(a[..., 3] > 0)
        if len(xs) == 0:
            raise SystemExit(f"png overlay {src}: empty")
        self.x0, self.y0 = int(xs.min()), int(ys.min())
        self.tile = np.ascontiguousarray(a[self.y0:ys.max() + 1, self.x0:xs.max() + 1])

    def draw(self, frame, t):
        o = self.o
        fi, fo = o.get("fade_in", 0.25), o.get("fade_out", 0.3)
        u_in = (t - o["t0"]) / max(fi, 1e-6)
        u_out = (o["t1"] - t) / max(fo, 1e-6)
        a = min(ease_out(u_in), min(max(u_out, 0.0), 1.0))
        if a <= 0.002:
            return
        if o.get("dim"):
            sc.dim(frame, o["dim"] * a)
        off = (1 - ease_out(u_in)) * 48
        slide = o.get("slide", "left")
        x = self.x0 - off if slide == "left" else self.x0
        y = self.y0 + o.get("dy", 0) + (off if slide == "up" else 0)
        sc.blit(frame, self.tile, x, y, alpha=a)


_orig = edit.make_overlay


def make_overlay(o):
    if o.get("type") == "png":
        return PngOverlay(o)
    return _orig(o)


edit.make_overlay = make_overlay

if __name__ == "__main__":
    edit.main()
