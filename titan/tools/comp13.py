#!/usr/bin/env python3
"""comp13.py [snap] [job ...] - ch13 v4 recap grids (wide angle, every state of one weapon in one frame).

The cut itself (edit/13-weapons-v4.json) runs the takes directly with state pills (edit.py "state");
only the closing grids per weapon need a comp. Rail reuses comp3s 13a-rails_grid3.
Takes: /mnt/500ssd/showcase/takes/13-weapons (build-next, look v3 / stock, com_seed 1).
"""
import os
import subprocess
import sys

sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tmp", "kit-git", "comp"))
import showcomp as S  # noqa: E402

T = "/mnt/500ssd/showcase/takes/13-weapons/"
OUT = "/mnt/500ssd/showcase/comp/13-weapons"


def v(p, start=0.0, dur=None):
    return S.VideoClip(T + p, start=start, duration=dur)


def lab(kind, text):
    return {"kind": kind, "text": text}


PLASMA = {1: "No trail", 2: "Particle trails", 3: "Goo", 4: "Star", 5: "Electric jelly", 6: "Mercury", 7: "Void"}
LG = {1: "Quake Live", 3: "Team Arena", 5: "Wide", 6: "Transparent", 17: "Tesla Helix", 18: "Ion Beam", 20: "Lumen Beam"}


def jobs():
    j = {}
    d = 1.8
    j["13p-plasma_wide_grid"] = lambda: S.grid(
        [v("13p-plasma-wide-stock/stock.mkv", 0, d)] + [v("13p-plasma-wide/s%d.mkv" % k, 0, d) for k in range(1, 8)],
        labels=[lab("stock", "STOCK"), lab("openql", "OPENQL · 1 %s" % PLASMA[1])] +
               [lab("on", "%d %s" % (k, PLASMA[k])) for k in range(2, 8)], cols=4, duration=d)
    d2 = 1.2
    ks = [1, 3, 5, 6, 17, 18, 20]
    j["13l-lg_wide_grid"] = lambda: S.grid(
        [v("13l-lg-wide-stock/stock.mkv", 0, d2)] + [v("13l-lg-wide/lg%02d.mkv" % k, 0, d2) for k in ks],
        labels=[lab("stock", "STOCK"), lab("openql", "OPENQL · 1 %s" % LG[1])] +
               [lab("on", "%d %s" % (k, LG[k])) for k in ks[1:]], cols=4, duration=d2)
    return j


def render(name, c):
    os.makedirs(OUT, exist_ok=True)
    master = os.path.join(OUT, name + ".mp4")
    if os.path.exists(master) and "--force" not in sys.argv:
        return master + " (kept)"
    part = os.path.join(OUT, name + ".part.mp4")
    S.render(c, part, proxy=None, prores=False, proxy_size=None, h264_crf=12, quiet=True, workers=3)
    os.replace(part, master)
    return master


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if a not in ("snap", "--force")]
    for name, mk in jobs().items():
        if args and name not in args:
            continue
        c = mk()
        if "snap" in sys.argv:
            os.makedirs(os.path.join(ROOT, "review/checks/13v4"), exist_ok=True)
            S.snap(c, c.duration * 0.5, os.path.join(ROOT, "review/checks/13v4/%s.jpg" % name))
        else:
            print(name, render(name, c), "%.2f s" % c.duration, flush=True)
