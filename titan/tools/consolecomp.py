#!/usr/bin/env python3
"""consolecomp.py - chapter 10 split: a console typing real `dc` commands on the left, the take they
produced on the right; the take starts on the frame Enter is pressed (it shows its first frame, dimmed,
while the commands type).

  consolecomp.py TAKE.mkv --line "dc freeze 281.30 6" --line "dc orbit ..." [--cps 28] [--hold 4.5]
                 [--take-start 0] [--caption "..."] -o out.mov --proxy out.mp4
"""
import argparse
import os
import sys
import textwrap

import numpy as np
from PIL import Image, ImageDraw

sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tmp", "kit-git", "comp"))
import showcomp as sc  # noqa: E402
from PIL import ImageFont  # noqa: E402

W, H, FR = sc.W, sc.H, sc.FR
MONO = "/usr/share/fonts/google-noto-vf/NotoSansMono[wght].ttf"
PANEL_W = W // 3                    # round 6: console a third, the take the right two-thirds at full height
VID = (PANEL_W, 0, W - PANEL_W, H)  # x, y, w, h of the take (cover-cropped)
FONT_PX = 76                        # about twice the first version
MARGIN = 64
LINE_H = 100


class Console(sc.Clip):
    def __init__(self, take, lines, cps=28.0, hold=4.5, take_start=0.0, caption=""):
        self.lines, self.cps, self.caption = lines, cps, caption
        self.font = ImageFont.truetype(MONO, FONT_PX)
        self.small = sc.font(True, 44)
        self.cols = int((PANEL_W - 2 * MARGIN - self.font.getlength("] ")) // self.font.getlength("0"))
        n = sum(len(l) for l in lines) + len(lines) * 6       # a small pause per line
        self.t_enter = 0.5 + n / cps
        self.take = sc.VideoClip(take, start=take_start)
        self.duration = self.t_enter + hold

    def _typed(self, t):
        """characters shown per original line at time t"""
        budget = max(0.0, (t - 0.5) * self.cps)
        out = []
        for l in self.lines:
            k = int(min(len(l), budget))
            out.append(k)
            budget -= len(l) + 6
            if budget < 0:
                budget = -1e9
        return out

    def frame(self, t):
        f = np.zeros((H, W, 3), np.uint8)
        f[:] = (11, 11, 12)
        im = Image.fromarray(f)
        d = ImageDraw.Draw(im)
        # panel
        d.rectangle((0, 0, PANEL_W, H), fill=(16, 17, 19))
        d.line((PANEL_W, 0, PANEL_W, H), fill=(40, 42, 46), width=2)
        sc.draw_text(d, MARGIN, 120, "CONSOLE", self.small, (*sc.LIME, 255), 8)
        typed = self._typed(t)
        active = next((i for i, l in enumerate(self.lines) if typed[i] < len(l)), None)
        y = 200
        cursor = None
        for li, l in enumerate(self.lines):
            k = typed[li]
            chunks = textwrap.wrap(l, self.cols, break_on_hyphens=False)
            pos = 0
            for j, ch in enumerate(chunks):
                start_ = l.find(ch, pos)
                pos = start_ + len(ch)
                shown = ch[:max(0, min(len(ch), k - start_))]
                prefix = "] " if j == 0 else "  "
                if j == 0 or shown:
                    d.text((MARGIN, y), prefix, font=self.font, fill=sc.LIME)
                d.text((MARGIN + self.font.getlength(prefix), y), shown, font=self.font, fill=sc.OFFWHITE)
                end_here = (li == active and start_ <= k <= start_ + len(ch) and (k < start_ + len(ch) or j == len(chunks) - 1)) \
                    or (active is None and li == len(self.lines) - 1 and j == len(chunks) - 1)
                if end_here and cursor is None:
                    cursor = (MARGIN + self.font.getlength(prefix + shown), y)
                y += LINE_H
            y += 36
        if cursor and (t < self.t_enter) and (active is not None or int(t * 2.5) % 2 == 0):
            cx, cy = cursor
            d.rectangle((cx + 4, cy + 12, cx + 44, cy + 96), fill=sc.LIME)
        if t >= self.t_enter:
            u = sc.ease_out(sc.seg(t, self.t_enter, 10 * FR))
            col = tuple(int(c * u) for c in sc.LIME)
            d.polygon([(MARGIN, y + 40), (MARGIN + 34, y + 60), (MARGIN, y + 80)], fill=col)
            sc.draw_text(d, MARGIN + 58, y + 60, "PLAYING IN DEMO TIME", sc.font(True, 52), (*col, 255), 4)
        # take
        tt = max(0.0, t - self.t_enter)
        v = self.take.frame(tt)
        x, yv, w, h = VID
        src = Image.fromarray(v)                      # cover crop to the panel
        sw = int(round(src.height * w / h))
        x0 = (src.width - sw) // 2
        tile = src.resize((w, h), Image.LANCZOS, box=(x0, 0, x0 + sw, src.height))
        if t < self.t_enter:
            tile = Image.fromarray((np.asarray(tile) * 0.35).astype(np.uint8))
        im.paste(tile, (x, yv))
        if self.caption:
            for k, ln in enumerate(textwrap.wrap(self.caption, 34)):
                sc.draw_text(d, MARGIN, H - 150 + k * 54, ln, sc.font(False, 40), (*sc.OFFWHITE, 200))
        return np.asarray(im)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("take")
    ap.add_argument("--line", action="append", required=True)
    ap.add_argument("--cps", type=float, default=28.0)
    ap.add_argument("--hold", type=float, default=4.5)
    ap.add_argument("--take-start", type=float, default=0.0)
    ap.add_argument("--caption", default="")
    ap.add_argument("-o", "--out", required=True)
    ap.add_argument("--proxy")
    ap.add_argument("--snap", type=float)
    a = ap.parse_args()
    c = Console(a.take, a.line, a.cps, a.hold, a.take_start, a.caption)
    if a.snap is not None:
        Image.fromarray(c.frame(a.snap)).save(a.out)
        return
    sc.render(c, a.out, a.proxy)


if __name__ == "__main__":
    main()
