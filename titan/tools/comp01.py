#!/usr/bin/env python3
"""comp01.py [snap] - chapter 01 (fixes, a speed-run) as one clip after the card:

  0.0 - 3.0   01a flicker: classic shotgun puff before (FX-53 reverted: spawned at the map origin) / after
              (32 u in front of the muzzle), frozen 50 ms after the shot, a lens loupe on the muzzle.
  3.0 - 14.0  list card: the five fixes tick in as the voice names them.
 14.0 - end   the countdown hits 0 big (15.0), the two closing lines, 0.5 s.

A countdown pill top-right ("5 FIXES · 15 S") runs in real seconds from the start of the clip and reads 0 at
15.0. 01b (water mask drawn once) was cut, round 8b: before/after differ only by launch noise (the fix saves a
pass, the picture is the same by construction), so it is a row of the list instead.
"""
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
T = "/mnt/500ssd/showcase/takes/01-fixes"
O = "/mnt/500ssd/showcase/comp/01-fixes"
CLOCK = 15.0
A_END, LIST_END, TOTAL = 3.0, 14.0, 19.6   # round 8b: the big digits only for 1 -> 0 and the two closing lines

ROWS = [  # (time the row appears, title, detail)
    (3.0, "Shotgun puff at the barrel", "it spawned at the map origin"),
    (3.15, "Water mask drawn once, not twice", "same picture, one pass fewer"),
    (5.5, "Every texture unit in one table", "checked when it compiles, and again at link"),
    (9.9, "macOS", "no Vulkan crash on vid_restart or quit · texture units 7 and up"),
    (10.9, "Console and menu", "piped commands run whole lines · solo games keep running with the menu open"),
]


def countdown_text(t):
    left = max(0, math.ceil(CLOCK - t - 1e-6))
    return "%d S" % left, left == 0


_pill_cache = {}


def pill_tile(txt, done):
    key = (txt, done)
    if key not in _pill_cache:
        fb = S.font(True, 46)
        lead = "5 FIXES"
        w = int(S.text_w(lead, fb, 4) + S.text_w(txt, fb, 2) + 140)
        h = 92

        def paint(d, ss):
            S.rrect(d, (0, 0, w * ss - 1, h * ss - 1), 46 * ss, fill=(8, 8, 9, 200), outline=(255, 255, 255, 40),
                    width=2 * ss)
            f = S.font(True, 46 * ss)
            S.draw_text(d, 40 * ss, h * ss / 2, lead, f, (*S.OFFWHITE, 255), 4 * ss)
            x = (40 + S.text_w(lead, fb, 4) + 22) * ss
            S.draw_text(d, x, h * ss / 2, "\u00b7", f, (*S.OFFWHITE, 140))
            S.draw_text(d, x + 38 * ss, h * ss / 2, txt, f, (*(S.LIME if not done else S.LIME), 255), 2 * ss)

        _pill_cache[key] = S.tile(w, h, paint)
    return _pill_cache[key]


class Countdown(S.Clip):
    """the pill top-right over a base clip, hidden from `hide` on"""

    def __init__(self, base, offset=0.0, hide=None):
        self.base, self.offset, self.hide, self.duration = base, offset, hide, base.duration

    def frame(self, t):
        f = self.base.frame(t)
        tc = t + self.offset
        if self.hide is not None and tc >= self.hide:
            return f
        txt, done = countdown_text(tc)
        tl = pill_tile(txt, done)
        e = S.ease_out(S.seg(tc, 0.0, 8 * S.FR))
        S.blit(f, tl, W - M - tl.width, M - (1 - e) * 20, alpha=e)
        return f


class ListCard(S.Clip):
    def __init__(self, t0, duration):
        self.t0, self.duration = t0, duration
        self.bg = S.backdrop()
        self.fb, self.fr, self.fn = S.font(True, 76), S.font(False, 44), S.font(True, 60)

    def frame(self, t):
        tc = t + self.t0
        im = Image.fromarray(self.bg.copy())
        d = ImageDraw.Draw(im, "RGBA")
        S.draw_text(d, M + 40, 210, "FIVE FIXES", S.font(True, 40), (*S.LIME, 255), 8)
        y0, step = 330, 196
        for i, (ta, title, detail) in enumerate(ROWS):
            u = S.ease_out(S.seg(tc, ta, 10 * S.FR))
            if u <= 0:
                continue
            y = y0 + i * step + (1 - u) * 24
            a = int(255 * u)
            # tick box
            bx, by, bs = M + 40, y - 34, 68
            d.rounded_rectangle((bx, by, bx + bs, by + bs), 16, outline=(*S.LIME, a), width=5,
                                fill=(*S.LIME, int(a * 0.95)))
            d.line([(bx + 16, by + 36), (bx + 29, by + 50), (bx + 53, by + 20)], fill=(11, 11, 12, a), width=8)
            S.draw_text(d, bx + bs + 44, y - 4, title, self.fb, (*S.OFFWHITE, a))
            S.draw_text(d, bx + bs + 46, y + 62, detail, self.fr, (*S.OFFWHITE, int(a * 0.62)))
        return np.array(im)


class Zero(S.Clip):
    """the clock runs out big: 2, 1, 0 (lime, with a short pulse) over the backdrop"""

    def __init__(self, t0, duration):
        self.t0, self.duration = t0, duration
        self.bg = S.backdrop()
        self.cache = {}

    def frame(self, t):
        tc = t + self.t0
        left = max(0, math.ceil(CLOCK - tc - 1e-6))
        since = tc - (CLOCK - left) if left == 0 else tc - (CLOCK - left - 1)
        pulse = 1.0 - S.seg(since, 0, 14 * S.FR)
        key = (left, round(pulse * 14))
        if key not in self.cache:
            self.cache.clear()
            im = Image.fromarray(self.bg.copy())
            d = ImageDraw.Draw(im, "RGBA")
            size = int(420 * (1 + 0.06 * pulse))
            f = S.font(True, size)
            col = S.LIME if left == 0 else S.OFFWHITE
            S.draw_text(d, W / 2, H / 2 - 40, "%d" % left, f, (*col, 255), 0, "m")
            S.draw_text(d, W / 2, H / 2 + 230, "SECONDS LEFT", S.font(True, 44), (*S.OFFWHITE, 150), 10, "m")
            self.cache[key] = np.array(im)
        return self.cache[key].copy()


def build():
    after = S.VideoClip("%s/01a-shotgun-puff-after/on.mkv" % T, start=0.0, duration=A_END)
    before = S.VideoClip("%s/01a-shotgun-puff-before/on.mkv" % T, start=0.0, duration=A_END)
    fl = S.flicker(before, after, period=0.75, cycles=2, duration=A_END,
                   labels=("PUFF AT THE MAP ORIGIN", "PUFF AT THE BARREL"))
    fl = S.loupe(fl, keyframes=[(0.0, 1075, 470, 300, 1.0), (0.45, 1075, 470, 300, 2.0)], duration=A_END)
    fl = S.pill(fl, [(0.0, "cg_muzzleSmoke 0 \u00b7 classic puff")])
    seq = S.sequence([fl, ListCard(A_END, LIST_END - A_END), Zero(LIST_END, TOTAL - LIST_END)])
    return Countdown(seq, hide=LIST_END)


if __name__ == "__main__":
    os.makedirs(O, exist_ok=True)
    os.makedirs(os.path.join(ROOT, "review/comp/01-fixes"), exist_ok=True)
    c = build()
    if len(sys.argv) > 1 and sys.argv[1] == "snap":
        for t in (0.3, 1.0, 2.0, 4.0, 11.5, 14.2, 15.5):
            S.snap(c, t, os.path.join(ROOT, "review/checks/01-speedrun-%05.2f.jpg" % t))
    else:
        S.render(c, "%s/01-speedrun.mov" % O, proxy=os.path.join(ROOT, "review/comp/01-fixes/01-speedrun.mp4"),
                 quiet=True)
