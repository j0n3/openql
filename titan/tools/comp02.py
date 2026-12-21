#!/usr/bin/env python3
"""comp02.py [snap] - chapter 02 comps (demo and video tools).

02a-seek_split  vertical split, both halves seek from 0:05 to 9:12 of the okremix CA demo. Left
                cl_demoFastSeek 0: the old walk, one drawn frame per demo second, for the measured 6.11 s;
                right cl_demoFastSeek 1: 'seeking 9:12' for the measured 0.213 s, then the demo plays. Stopwatches
                show the measured cl_demoSeekMsec medians (review/checks/seek-02a.json, 3 runs each, film build,
                1440p, showcase look); each half then plays the demo from 9:12 from the moment it landed.
02b-shutter_grid  2x2: cl_aviMotionBlur 16 with cl_aviShutter 0 / 90 / 180 / 360, a fast orbit over a rail, 0.5x.
02c-rocket_flyby  rocket chase at 0.25x, cl_aviMotionBlur 16, cl_aviShutter 360.
02d-dutch         orbit with an 8-degree dutch roll, cl_aviMotionBlur 16, cl_aviShutter 180.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tmp", "kit-git", "comp"))
import showcomp as S  # noqa: E402

W, H, M = S.W, S.H, S.M
T = "/mnt/500ssd/showcase/takes/02-tools"
O = "/mnt/500ssd/showcase/comp/02-tools"
MONO = "/usr/share/fonts/google-noto-vf/NotoSansMono[wght].ttf"

seek = json.load(open(os.path.join(ROOT, "review/checks/seek-02a.json")))["summary"]
T_WALK = seek["0"]["median_seek_ms"] / 1000.0      # 6.114
T_FAST = seek["1"]["median_seek_ms"] / 1000.0      # 0.213
HALF = W // 2


class Frames:
    """random access to a short take, decoded once into memory at half width (center crop)"""

    def __init__(self, path, n=None):
        import subprocess
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-vf", "crop=%d:%d:%d:0" % (HALF, H, (W - HALF) // 2),
                              "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], capture_output=True, check=True).stdout
        self.f = np.frombuffer(raw, np.uint8).reshape(-1, H, HALF, 3)

    def at(self, i):
        return self.f[int(max(0, min(len(self.f) - 1, i)))]


class SeekSplit(S.Clip):
    def __init__(self, duration=7.2):
        self.duration = duration
        self.walk = Frames("%s/02a2-seek-walk/on.mkv" % T)
        self.land = Frames("%s/02a2-seek-land/on.mkv" % T)
        self.fw = S.font(True, 120)
        self.fl = S.font(True, 44)
        self.fs = S.font(True, 50)

    def _half(self, t, t_land, walking):
        if t < t_land:
            if walking:
                return self.walk.at(t / t_land * (len(self.walk.f) - 1)).copy(), False
            f = (self.walk.at(0).astype(np.float32) * 0.35).astype(np.uint8)
            return f, False
        return self.land.at((t - t_land) * 60).copy(), True

    def frame(self, t):
        out = np.zeros((H, W, 3), np.uint8)
        for k, (t_land, label, walking) in enumerate(((T_WALK, "cl_demoFastSeek 0", True),
                                                      (T_FAST, "cl_demoFastSeek 1", False))):
            f, landed = self._half(t, t_land, walking)
            out[:, k * HALF:(k + 1) * HALF] = f
        im = Image.fromarray(out)
        d = ImageDraw.Draw(im, "RGBA")
        d.rectangle((HALF - 3, 0, HALF + 3, H), fill=(11, 11, 12, 255))
        for k, (t_land, label) in enumerate(((T_WALK, "cl_demoFastSeek 0"), (T_FAST, "cl_demoFastSeek 1"))):
            cx = k * HALF + HALF / 2
            shown = min(t, t_land)
            landed = t >= t_land
            txt = "%.2f s" % shown
            w = S.text_w(txt, self.fw) + 120
            d.rounded_rectangle((cx - w / 2, M, cx + w / 2, M + 170), 40, fill=(8, 8, 9, 190), outline=(255, 255, 255, 40), width=2)
            S.draw_text(d, cx, M + 85, txt, self.fw, (*(S.LIME if landed else S.OFFWHITE), 255), 0, "m")
            S.draw_text(d, cx, M + 230, label, self.fl, (*S.OFFWHITE, 220), 2, "m")
            if not landed and k == 1:
                S.draw_text(d, cx, H / 2, "seeking 9:12", self.fs, (*S.OFFWHITE, 200), 3, "m")
            if not landed and k == 0:
                pos = 5 + min(t / t_land, 1.0) * (552 - 5)
                S.draw_text(d, cx, H - M - 30, "%d:%02d" % (pos // 60, pos % 60), self.fs, (*S.OFFWHITE, 200), 3, "m")
        chip = "SEEK 0:05 TO 9:12"
        fc = S.font(True, 40)
        cw = S.text_w(chip, fc, 8) + 90
        d.rounded_rectangle((W / 2 - cw / 2, H - M - 160, W / 2 + cw / 2, H - M - 76), 42, fill=(8, 8, 9, 210),
                            outline=(255, 255, 255, 40), width=2)
        S.draw_text(d, W / 2, H - M - 118, chip, fc, (*S.OFFWHITE, 200), 8, "m")
        return np.array(im)


class CenterChip(S.Clip):
    """a fixed chip at the centre of a grid (the setting all four cells share)"""

    def __init__(self, base, text):
        self.base, self.duration = base, base.duration
        f = S.font(True, 44)
        w, h = S.text_w(text, f) + 90, 92

        def paint(d, ss):
            S.rrect(d, (0, 0, w * ss - 1, h * ss - 1), 46 * ss, fill=(8, 8, 9, 225), outline=(*S.LIME, 200), width=3 * ss)
            S.draw_text(d, w * ss / 2, h * ss / 2, text, S.font(True, 44 * ss), (*S.OFFWHITE, 255), 0, "m")

        self.tile = S.tile(w, h, paint)

    def frame(self, t):
        f = self.base.frame(t)
        e = S.ease_out(S.seg(t, 0.1, 10 * S.FR))
        S.blit(f, self.tile, int(W / 2 - self.tile.width / 2), int(H / 2 - self.tile.height / 2), alpha=e)
        return f


def jobs():
    v = lambda name, d=None, st=0.0: S.VideoClip("%s/%s.mkv" % (T, name), start=st, duration=d)
    g = "02b3-shutter-grid"   # round 8b: the clean part of the 02b orbit at 0.5x
    grid = S.grid([v(g + "/s000", 3.4), v(g + "/s090", 3.4), v(g + "/s180", 3.4), v(g + "/s360", 3.4)],
                  labels=["cl_aviShutter 0", "cl_aviShutter 90", "cl_aviShutter 180", "cl_aviShutter 360"], cols=2,
                  duration=3.4)
    return {
        "02a-seek_split": lambda: SeekSplit(),
        "02b-shutter_grid": lambda: CenterChip(grid, "cl_aviMotionBlur 16"),
        "02c-rocket_flyby": lambda: S.pill(v("02c-rocket-flyby/on", 5.8),
                                           [(0.0, "cl_aviMotionBlur 16 \u00b7 cl_aviShutter 360 \u00b7 timescale 0.25")]),
        "02d-dutch": lambda: S.pill(v("02d-dutch/on", 8.5), [(0.0, "cl_aviMotionBlur 16 \u00b7 cl_aviShutter 180")]),
    }


if __name__ == "__main__":
    os.makedirs(O, exist_ok=True)
    os.makedirs(os.path.join(ROOT, "review/comp/02-tools"), exist_ok=True)
    only = [a for a in sys.argv[1:] if a != "snap"]
    for name, mk in jobs().items():
        if only and name not in only:
            continue
        c = mk()
        if "snap" in sys.argv:
            for t in ((0.1, 0.5, 3.0, 6.5) if name.startswith("02a") else (1.0,)):
                S.snap(c, t, os.path.join(ROOT, "review/checks/%s-%04.1f.jpg" % (name, t)))
        else:
            S.render(c, "%s/%s.mov" % (O, name), proxy=os.path.join(ROOT, "review/comp/02-tools/%s.mp4" % name), quiet=True)
