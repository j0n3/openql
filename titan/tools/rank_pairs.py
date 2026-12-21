#!/usr/bin/python3 -I
"""Rank the off/on scout pairs (scout/09-edgechips/scout-pairs-<map>/{off,on}_cam<i>_t<t>.jpg): % of pixels whose luma
changes by more than 12 (where the chips change the picture) and the mean luma of the on still (readable frames).
Writes scout/09-edgechips/pairs-rank.json and a sheet of the best pairs (off | on | |diff|x4)."""
import glob, json, os, re, subprocess, sys
import numpy as np

ROOT = "/home/j0n3/showcase/scout/09-edgechips"


def load(p, w=1280, h=720):
    r = subprocess.run(["ffmpeg", "-v", "error", "-i", p, "-vf", "scale=%d:%d" % (w, h), "-f", "rawvideo", "-pix_fmt", "gray", "-"],
                       capture_output=True).stdout
    return np.frombuffer(r, np.uint8).reshape(h, w).astype(np.int16)


rows = []
for d in sorted(glob.glob(os.path.join(ROOT, "scout-pairs-*"))):
    m = d.split("scout-pairs-")[1]
    for on in sorted(glob.glob(os.path.join(d, "on_cam*_t*.jpg"))):
        off = on.replace("/on_cam", "/off_cam")
        if not os.path.exists(off):
            continue
        a, b = load(off), load(on)
        dd = np.abs(a - b)
        rows.append({"map": m, "cam": int(re.search(r"cam(\d+)", on).group(1)), "changed_pct": round(float((dd > 12).mean() * 100), 2),
                     "mean_luma": round(float(b.mean()), 1), "off": off, "on": on})
for r in rows:
    # readable and visibly changed; too much change usually means a different view (particles, a player)
    r["score"] = round(min(r["changed_pct"], 6.0) * min(r["mean_luma"], 90) / 90, 3)
rows.sort(key=lambda r: -r["score"])
json.dump(rows, open(os.path.join(ROOT, "pairs-rank.json"), "w"), indent=1)
top = rows[:int(sys.argv[1]) if len(sys.argv) > 1 else 12]
args, fc = [], ""
for i, r in enumerate(top):
    args += ["-i", r["off"], "-i", r["on"]]
    fc += ("[%d]scale=480:270[a%d];[%d]scale=480:270,split[b%d][c%d];[a%d]split[a%dx][a%dy];[a%dy][c%d]blend=all_mode=difference,"
           "lutyuv=y=val*4:u=128:v=128[d%d];[a%dx][b%d][d%d]hstack=3,drawtext=fontfile=/home/j0n3/showcase/build/content/pak01/fonts/Barlow-Bold.ttf:"
           "text=%s %d  %.1fpct  Y%.0f:fontcolor=yellow:fontsize=22:x=6:y=6[r%d];") % (
        2 * i, i, 2 * i + 1, i, i, i, i, i, i, i, i, i, i, i, r["map"], r["cam"], r["changed_pct"], r["mean_luma"], i)
fc += "".join("[r%d]" % i for i in range(len(top))) + "vstack=%d" % len(top)
subprocess.run(["ffmpeg", "-v", "error", "-y"] + args + ["-filter_complex", fc, os.path.join(ROOT, "pairs-top.jpg")], check=True)
for r in top:
    print(r["map"], r["cam"], r["changed_pct"], r["mean_luma"], r["score"])
