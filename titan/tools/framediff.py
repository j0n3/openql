#!/usr/bin/python3 -I
"""Frame statistics for showcase takes (decoded at full resolution, 8-bit, Y'CbCr 4:2:0 as stored).

  framediff.py pair A.mkv B.mkv [--json out.json]   per-frame mean |A-B| (0..255 code values) of Y,
                                                    plus % of pixels with |dY| > 2 and > 8
  framediff.py self A.mkv [--json out.json]         consecutive-frame mean |dY| inside one take:
                                                    repeated frames show up as exact zeros
"""
import argparse, json, subprocess, sys
import numpy as np


def frames(path, w, h):
    # Y plane only, exact (no scaling, no colour conversion)
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-i", path, "-map", "0:v:0", "-vf", "extractplanes=y",
                          "-f", "rawvideo", "-pix_fmt", "gray", "-"], stdout=subprocess.PIPE)
    n = w * h
    while True:
        b = p.stdout.read(n)
        if len(b) < n:
            break
        yield np.frombuffer(b, np.uint8).reshape(h, w)
    p.wait()


def size(path):
    r = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height",
                        "-of", "csv=p=0", path], capture_output=True, text=True)
    w, h = r.stdout.strip().split(",")[:2]
    return int(w), int(h)


def summary(vals):
    a = np.array(vals, dtype=np.float64)
    return {"n": int(a.size), "mean": round(float(a.mean()), 5) if a.size else None,
            "max": round(float(a.max()), 5) if a.size else None, "min": round(float(a.min()), 5) if a.size else None}


def pair(a, b):
    w, h = size(a)
    mad, gt2, gt8 = [], [], []
    for fa, fb in zip(frames(a, w, h), frames(b, w, h)):
        d = np.abs(fa.astype(np.int16) - fb.astype(np.int16))
        mad.append(float(d.mean()))
        gt2.append(float((d > 2).mean() * 100))
        gt8.append(float((d > 8).mean() * 100))
    return {"a": a, "b": b, "frames": len(mad), "mean_abs_diff_Y": summary(mad), "pct_px_gt2": summary(gt2),
            "pct_px_gt8": summary(gt8), "per_frame_mad": [round(x, 4) for x in mad]}


def self_(a):
    w, h = size(a)
    prev, d = None, []
    for f in frames(a, w, h):
        if prev is not None:
            d.append(float(np.abs(f.astype(np.int16) - prev.astype(np.int16)).mean()))
        prev = f
    zeros = [i + 1 for i, x in enumerate(d) if x == 0.0]
    arr = np.array(d) if d else np.zeros(1)
    med = float(np.median(arr))
    low = [i + 1 for i, x in enumerate(d) if x < 0.1 * med]
    return {"file": a, "frames": len(d) + 1, "consecutive_mad": summary(d), "median": round(med, 4),
            "repeated_frames (exact 0)": zeros, "frames_below_10pct_of_median": low,
            "per_step": [round(x, 4) for x in d]}


def main():
    p = argparse.ArgumentParser()
    p.add_argument("mode", choices=["pair", "self"])
    p.add_argument("files", nargs="+")
    p.add_argument("--json")
    a = p.parse_args()
    r = pair(*a.files[:2]) if a.mode == "pair" else self_(a.files[0])
    if a.json:
        json.dump(r, open(a.json, "w"), indent=1)
    short = {k: v for k, v in r.items() if not k.startswith("per_")}
    print(json.dumps(short, indent=1))


if __name__ == "__main__":
    main()
