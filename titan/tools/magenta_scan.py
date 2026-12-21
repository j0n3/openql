#!/usr/bin/env python3
"""magenta_scan.py TAKE.mkv ... - share of frames/pixels in the magenta range of the workshop 'Gibs XL v2'
blood (R>140, B>80, G<90, B>G+50, R>B), sampled every 0.25 s at 320x180. Read-only."""
import json, subprocess, sys
import numpy as np
res = {}
for p in sys.argv[1:]:
    r = subprocess.run(["ffmpeg", "-v", "error", "-i", p, "-vf", "fps=4,scale=320:180", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                       capture_output=True).stdout
    a = np.frombuffer(r, np.uint8).reshape(-1, 180, 320, 3).astype(int)
    if not len(a):
        print("no frames:", p); continue
    R, G, B = a[..., 0], a[..., 1], a[..., 2]
    m = (R > 140) & (B > 80) & (G < 90) & (B > G + 50) & (R > B)
    per = m.reshape(len(a), -1).mean(1) * 100
    res[p] = {"frames": len(a), "max_pct": round(float(per.max()), 3), "frames_over_0.05pct": int((per > 0.05).sum()),
              "worst_t": round(float(per.argmax() / 4), 2)}
    print(f"{res[p]['max_pct']:7.3f}% max  {res[p]['frames_over_0.05pct']:4d}/{len(a):<4d} frames  t={res[p]['worst_t']:6.2f}  {p}", flush=True)
json.dump(res, open("/home/j0n3/showcase/review/checks/magenta/scan.json", "w"), indent=1)
