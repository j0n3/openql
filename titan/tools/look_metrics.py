#!/usr/bin/python3 -I
"""Clipped pixels (any channel >= 250) and mean / p99 luma (Rec.709 weights on the 8-bit output) of look stills."""
import json, os, subprocess, sys
import numpy as np
ROOT = "/home/j0n3/showcase"
FRAMES = {"cold_pre": ("look-cold", "_t417.65.jpg"), "cold_blast": ("look-cold", "_t417.86.jpg"), "ts_ca1_arch": ("look-ts_ca1", "_t63.jpg")}
def load(p):
    r = subprocess.run(["ffmpeg", "-v", "error", "-i", p, "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], capture_output=True).stdout
    return np.frombuffer(r, np.uint8).reshape(1440, 2560, 3).astype(np.float32)
rows = {}
for cand in sys.argv[1:]:
    rows[cand] = {}
    for fk, (sp, suf) in FRAMES.items():
        p = os.path.join(ROOT, "scout/look", sp + ("-v1ref" if cand == "v1" else ""), cand + suf)
        a = load(p)
        y = 0.2126 * a[..., 0] + 0.7152 * a[..., 1] + 0.0722 * a[..., 2]
        rows[cand][fk] = {"clipped_pct": round(float((a.max(axis=2) >= 250).mean() * 100), 2), "mean_luma": round(float(y.mean()), 1),
                          "p99_luma": round(float(np.percentile(y, 99)), 1), "file": p}
json.dump(rows, open(os.path.join(ROOT, "review/look/metrics.json"), "w"), indent=1)
for c, r in rows.items():
    print("%-26s" % c + "".join("  %s %5.2f%% clip Y%5.1f p99 %5.1f" % (k, r[k]["clipped_pct"], r[k]["mean_luma"], r[k]["p99_luma"]) for k in FRAMES))
