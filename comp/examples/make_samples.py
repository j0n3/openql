#!/usr/bin/env python3
"""Render one sample of every showcomp device plus a ~20 s sample chapter.

    python3 comp/examples/make_samples.py --src DIR_WITH_STILLS --out OUT_DIR [--only flicker,wipe] [--workers 4]

DIR_WITH_STILLS holds the before/after stills of branch origin/pr-assets
(ssao-before.jpg ... dof-on.jpg).  The stills carry a burned-in caption in the
top-left corner, so they are first cropped (top 92 px) and rescaled to 1440p.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
from PIL import Image  # noqa: E402

import showcomp as sc  # noqa: E402


def prep(src, dst, crop_top=92):
    if not os.path.exists(dst):
        im = Image.open(src).convert("RGB")
        im = im.crop((0, crop_top, im.width, im.height)).resize((sc.W, sc.H), Image.LANCZOS)
        im.save(dst)
    return dst


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--only", default="")
    ap.add_argument("--workers", type=int, default=0, help="0 = auto")
    ap.add_argument("--no-prores", action="store_true", help="only h264 proxies (quick check)")
    a = ap.parse_args()
    pdir = os.path.join(a.src, "prep")
    os.makedirs(pdir, exist_ok=True)
    P = {n: prep(os.path.join(a.src, n + ".jpg"), os.path.join(pdir, n + ".png"))
         for n in ["sun-off", "sun-on", "film-off", "film-on", "hdr-off", "hdr-on", "dof-off", "dof-on",
                   "shadows-off", "shadows-on"]}
    out = a.out
    only = set(x for x in a.only.split(",") if x)
    results = {}

    def go(name, c, **kw):
        if only and name not in only:
            return
        print(f"== {name} ({c.duration:.1f}s)", file=sys.stderr)
        mov = os.path.join(out, f"{name}.mov")
        prox = os.path.join(out, "proxy", f"{name}.mp4")
        results[name] = sc.render(c, mov, proxy=prox, prores=not a.no_prores, workers=a.workers,
                                  quiet=False) if not a.no_prores else \
            sc.render(c, mov, proxy=prox, prores=False, workers=a.workers)

    sun = ("sun-off", "sun-on")
    go("flicker", sc.pill(sc.flicker(P["sun-off"], P["sun-on"], 0.8, 3),
                          [(0.0, "r_sunShadows 0"), (0.8, "r_sunShadows 2"), (1.6, "r_sunShadows 0"),
                           (2.4, "r_sunShadows 2"), (3.2, "r_sunShadows 0"), (4.0, "r_sunShadows 2")]))
    go("wipe", sc.wipe(P["film-off"], P["film-on"], duration=6.0, angle=5.0))
    go("heat", sc.heat(P["shadows-off"], P["shadows-on"], gain=[(0, 10), (1.2, 10), (3.2, 28)], duration=4.0))
    go("grid", sc.grid([P["film-off"], P["film-on"], P["hdr-on"], P["dof-on"]],
                       [("r_film", "0"), ("r_film", "1"), ("r_hdr", "1"), ("r_dof", "1")], cols=2, duration=4.0))
    go("loupe", sc.loupe(P["hdr-on"], duration=4.5, mode="lens", keyframes=[
        (0, 1550, 790, 250, 2.0), (1.2, 1550, 790, 250, 4.0), (2.4, 1550, 790, 250, 4.0), (3.4, 1090, 745, 250, 4.0), (4.5, 1090, 745, 250, 4.0)]))
    go("loupe_inset", sc.loupe(P["hdr-on"], duration=4.0, mode="inset", center=(1550, 790), radius=300, zoom=4.0))
    go("pill", sc.pill(sc.clip(P["hdr-on"], 4.0),
                       [(0.4, "r_edgeChip 0"), (1.6, "r_edgeChip 1"), (2.8, [("r_edgeChip", "1"), ("r_edgeChipRim", "0.5")]),
                        (3.5, None)]))
    go("card", sc.card(9, "Edge chips", "+9,477 lines \u00b7 1 file", [5, 6],
                       ["r_edgeChip", "r_edgeChipRim", "r_edgeChipSize", "r_edgeChipSeed", "r_edgeChipDebug"],
                       duration=3.0))
    go("footer", sc.footer(sc.clip(P["hdr-on"], 3.0), "0.42 ms/frame", "off", "latched"))
    go("counter", sc.counter(None, 0, 171, "frames per second", "fixed capture timeline", suffix="", duration=3.5))
    go("title", sc.title(duration=5.0))

    # ---- 20 s sample chapter: card -> flicker -> wipe -> heat -> footer
    d_ = 3.0
    ch = sc.sequence([
        sc.card(9, "Edge chips", "+9,477 lines \u00b7 1 file", [5, 6], ["r_edgeChip", "r_edgeChipRim"], duration=3.0),
        sc.pill(sc.flicker(P["sun-off"], P["sun-on"], 0.8, 2),
                [(0.0, "r_sunShadows 0"), (0.8, "r_sunShadows 2"), (1.6, "r_sunShadows 0"), (2.4, "r_sunShadows 2")]),
        sc.pill(sc.wipe(P["film-off"], P["film-on"], duration=6.0, angle=5.0),
                [(0.0, "r_film 0"), (2.4, "r_film 1")]),
        sc.pill(sc.heat(P["shadows-off"], P["shadows-on"], gain=[(0, 10), (1.2, 10), (3.2, 28)], duration=4.5),
                [(0.0, "r_playerShadows 1")]),
        sc.footer(sc.clip(P["dof-on"], 3.0), "0.42 ms/frame", "off", "live"),
    ])
    if not only or "chapter" in only:
        print(f"== chapter ({ch.duration:.1f}s)", file=sys.stderr)
        results["chapter"] = sc.render(ch, os.path.join(out, "chapter_sample.mp4"), prores=False, proxy_size=None,
                                       h264_crf=18, workers=a.workers)
    for k, v in results.items():
        print(f"{k:12s} {v['frames']:5d} frames  {v['fps']:.2f} fps  {v['per_output_second']:.1f} s per 1 s of output")


if __name__ == "__main__":
    main()
