#!/usr/bin/env python3
"""comp3s.py [snap] [job ...] - three-state comps (STOCK -> OPENQL -> OPENQL + subject) for chapters 08, 09, 12, 13
(main unit's share of review/checks/stock/plan.md; the cold open is on hold, 13b2/13c1/13c2 are replaced by the
ch13 rebuild). Devices from showcomp (second unit, a68d9c3): flicker3, states, cut, wipe3, grid with state labels.

Takes: STOCK = <shot>-stock3 (look stock, build-lavaswirl); OPENQL / subject = <shot>-3s (look v3, build-next =
seed + lava fix + fx/69); com_seed 1 everywhere, same cameras and demo times. 13d3 uses its seeded pair on the SSD.
Masters: full-resolution H.264 CRF 12 (disk: /home and the SSD are both near their limits), proxies 1280x720.
"""
import os
import subprocess
import sys

import numpy as np
from PIL import Image

sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tmp", "kit-git", "comp"))
import showcomp as S  # noqa: E402

W, H = S.W, S.H
O = "/home/j0n3/showcase/overflow/takes"
SSD = "/mnt/500ssd/showcase"
OUT = "/home/j0n3/showcase/overflow/comp3s"
STOCK = ("stock", "STOCK")
OPENQL = ("openql", "OPENQL")


def on(text):
    return ("on", "OPENQL + " + text)


def v(path, start=0.0, dur=None):
    return S.VideoClip(path if path.startswith("/") else os.path.join(O, path), start=start, duration=dur)


class Crop(S.Clip):
    """a region of a clip blown up to the full frame (for a grid cell)"""

    def __init__(self, base, cx, cy, w, h):
        self.base, self.duration = base, base.duration
        self.box = (int(cx - w / 2), int(cy - h / 2), int(cx + w / 2), int(cy + h / 2))

    def frame(self, t):
        return np.array(Image.fromarray(self.base.frame(t)).resize((W, H), Image.LANCZOS, box=self.box))


def live(stock_take, take, dur, events, stock_dur=1.2):
    """STOCK cut-in from the stock take, then the live-toggle take with state tags at its ramp times."""
    a = S.states(v(stock_take, 0.0, stock_dur), [(0.0, STOCK)])
    b = S.states(v(take, 0.0, dur), events)
    return S.cut([a, b])


def jobs():
    j = {}
    j["08a-sunshafts_3s"] = lambda: live("08-lights/08a-sunshafts-castle-stock3/stock.mkv", "08-lights/08a-sunshafts-castle-3s/on.mkv", 8.0,
                                         [(0.0, OPENQL), (2.5, on("r_sunShafts")), (5.0, ("on", "r_sunShaftsDebug 1")), (6.5, on("r_sunShafts"))])
    j["08b3-softbeams_3s"] = lambda: live("08-lights/08b3-softbeams-wall-stock3/stock.mkv", "08-lights/08b3-softbeams-wall-3s/on.mkv", 6.0,
                                          [(0.0, OPENQL), (2.0, on("r_softBeams 1")), (4.0, on("r_softBeams 3"))])
    j["08c-lens_3s"] = lambda: live("08-lights/08c-lens-blast-stock3/stock.mkv", "08-lights/08c-lens-blast-3s/on.mkv", 5.35,
                                    [(0.0, OPENQL), (1.8, on("r_lensFlare")), (3.3, on("r_lensFlare + r_lensDirt"))])
    j["08d3-insects_3s"] = lambda: S.cut([S.states(v("08-lights/08d3-insects-lamp-stock3/stock.mkv", 0.0, 1.2), [(0.0, STOCK)]),
                                          v(SSD + "/comp/08-lights/08d3-insects_loupe.mov")])
    T9 = "09-edgechips/"
    j["09b2-ledge_flicker3"] = lambda: S.flicker3(v(T9 + "09b2-ledge-flicker-stock3/stock.mkv"), v(T9 + "09b2-ledge-flicker-3s/off.mkv"),
                                                  v(T9 + "09b2-ledge-flicker-3s/on.mkv"), period=0.8, cycles=2, subject="r_edgeChip")
    j["09c2-silhouette_wipe3"] = lambda: S.wipe3(v(T9 + "09c2-silhouette-wipe-stock3/stock.mkv"), v(T9 + "09c2-silhouette-wipe-3s/off.mkv"),
                                                 v(T9 + "09c2-silhouette-wipe-3s/on.mkv"), duration=5.0)
    j["09d4-joint_loupe3"] = lambda: S.loupe(S.flicker3(v(T9 + "09d4-tvzoom-joint-long-stock3/stock.mkv", 1.3), v(T9 + "09d4-tvzoom-joint-long-3s/off.mkv", 1.3),
                                                        v(T9 + "09d4-tvzoom-joint-long-3s/on.mkv", 1.3), period=0.8, cycles=2, subject="r_edgeChip"),
                                             keyframes=[(0, 1390, 530, 260, 1.0), (0.6, 1390, 530, 330, 2.2), (4.8, 1390, 530, 330, 2.2)], mode="lens")

    def grid09():
        c = lambda n: v(T9 + "09g2-grid-edge-3s/%s.mkv" % n, 0.0, 4.0)
        crop = S.FlickerN([Crop(c("chip1"), 1291, 1260, 640, 360), Crop(c("chip2"), 1291, 1260, 640, 360)],
                          [("on", "chip 1"), ("on", "chip 2")], 0.8, 3, 4.0, [1.0, 1.0])
        return S.grid([v(T9 + "09g2-grid-edge-stock3/stock.mkv", 0.0, 4.0), c("chip0"), c("chip1"), c("chip2"), c("depth3"), crop],
                      labels=[{"kind": "stock", "text": "STOCK"}, {"kind": "openql", "text": "OPENQL · r_edgeChip 0"},
                              {"kind": "on", "text": "r_edgeChip 1"}, {"kind": "on", "text": "r_edgeChip 2"},
                              {"kind": "on", "text": "r_edgeChipDepth 3"}, {"kind": "on", "text": "chip 1 / chip 2 · 4x"}],
                      cols=3, duration=4.0)
    j["09g2-depth_grid3"] = grid09
    j["12b2-ssr_3s"] = lambda: live("12-blood/12b2-ssr-flick-stock3/stock.mkv", "12-blood/12b2-ssr-flick-3s/flick.mkv", 4.0,
                                    [(0.0, OPENQL), (0.8, on("r_ssr")), (1.6, OPENQL), (2.4, on("r_ssr")), (3.2, OPENQL)], stock_dur=1.0)
    T13 = "13-weapons/"
    j["13a-rails_grid3"] = lambda: S.grid([v(T13 + "13a-rails-stock3/stock.mkv")] + [v(T13 + "13a-rails-3s/rs%d.mkv" % k) for k in range(1, 7)],
                                          labels=[{"kind": "stock", "text": "STOCK"}, {"kind": "openql", "text": "OPENQL · cg_railStyle 1"}] +
                                                 [{"kind": "on", "text": "cg_railStyle %d" % k} for k in range(2, 7)],
                                          cols=4, duration=1.5)
    j["13d3-debris_flicker3"] = lambda: S.flicker3(v(T13 + "13d3-debris-trinity-stock3/stock.mkv"), v(SSD + "/takes/13-weapons/13d3-debris-trinity/debris0.mkv"),
                                                   v(SSD + "/takes/13-weapons/13d3-debris-trinity/debris1.mkv"), period=0.8, cycles=2, subject="cg_impactDebris")
    j["13e-shockwave_split3"] = lambda: S.split3(v(T13 + "13e-shockwave-stock3/stock.mkv"), v(T13 + "13e-shockwave-3s/sw0.mkv"),
                                                 v(T13 + "13e-shockwave-3s/sw1.mkv"), mode="thirds", duration=2.6,
                                                 states=[STOCK, OPENQL, on("r_shockwave")])
    return j


def render(name, c):
    os.makedirs(OUT, exist_ok=True)
    master = os.path.join(OUT, name + ".mp4")
    proxy = os.path.join(ROOT, "review/comp/3s", name + ".mp4")
    if os.path.exists(master) and os.path.exists(proxy) and "--force" not in sys.argv:
        return master + " (kept)"
    part = os.path.join(OUT, name + ".part.mp4")  # a killed render never leaves a master that looks finished
    # workers=3: the two units comp at once and 8 workers with uncapped decoders hit the OOM killer
    S.render(c, part, proxy=None, prores=False, proxy_size=None, h264_crf=12, quiet=True, workers=3)
    os.replace(part, master)
    os.makedirs(os.path.dirname(proxy), exist_ok=True)
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", master, "-vf", "scale=1280:720:flags=lanczos", "-c:v", "libx264", "-preset", "fast",
                    "-crf", "20", "-pix_fmt", "yuv420p", "-movflags", "+faststart", proxy], check=True)
    return master


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if a not in ("snap", "--force")]
    for name, mk in jobs().items():
        if args and name not in args:
            continue
        c = mk()
        if "snap" in sys.argv:
            os.makedirs(os.path.join(ROOT, "review/checks/3s"), exist_ok=True)
            for t in (0.5, c.duration * 0.55):
                S.snap(c, t, os.path.join(ROOT, "review/checks/3s/%s-%04.1f.jpg" % (name, t)))
        else:
            print(name, render(name, c), "%.2f s" % c.duration, flush=True)
