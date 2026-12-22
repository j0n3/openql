#!/usr/bin/env python3
"""style_steps.py - measure each style take of a ch13 weapon against a reference style.

  style_steps.py <out.json> <ref.mkv> <name>=<take.mkv> [...]

Per take, over every frame (decoded at 640x360 luma): mean |dY| against the reference,
% of pixels over 8, and roi95 = the mean of the 5% of pixels with the largest time-averaged
difference (the effect region).  Noise floor between launches of one build: mean 0.5-0.9.
"""
import json
import subprocess
import sys

import numpy as np

W, H = 640, 360


def load(p):
    r = subprocess.run(["ffmpeg", "-v", "error", "-i", p, "-vf", "scale=%d:%d,format=gray" % (W, H), "-f", "rawvideo", "-"],
                       capture_output=True, stdin=subprocess.DEVNULL, check=True).stdout
    return np.frombuffer(r, np.uint8).reshape(-1, H, W).astype(np.float32)


def main():
    out, ref = sys.argv[1], load(sys.argv[2])
    res = {}
    for arg in sys.argv[3:]:
        name, path = arg.split("=", 1)
        x = load(path)
        n = min(len(x), len(ref))
        d = np.abs(x[:n] - ref[:n])
        dm = d.mean(0)
        res[name] = dict(mean=round(float(d.mean()), 2), px8=round(float((d > 8).mean() * 100), 2),
                         roi95=round(float(dm[dm >= np.percentile(dm, 95)].mean()), 2))
        print("%-8s mean %6.2f  px>8 %5.1f%%  roi95 %6.1f" % (name, res[name]["mean"], res[name]["px8"], res[name]["roi95"]), flush=True)
    json.dump(dict(reference=sys.argv[2], steps=res), open(out, "w"), indent=1)


if __name__ == "__main__":
    main()
