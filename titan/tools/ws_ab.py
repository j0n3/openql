#!/usr/bin/env python3
"""ws_ab.py - polluted vs clean capture-home stills (shots/ws-check/items*.json): mean |dY| and % px >8 at 1280x720,
full frame and per 4x4 tile max (local changes such as one wall texture), plus a side-by-side sheet.
Writes review/checks/ws-polluted-vs-clean2.json and .jpg."""
import glob, json, os, subprocess, sys
import numpy as np
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)


def load(p):
    r = subprocess.run(["ffmpeg", "-v", "error", "-i", p, "-vf", "scale=1280:720", "-f", "rawvideo", "-pix_fmt", "gray", "-"],
                       capture_output=True).stdout
    return np.frombuffer(r, np.uint8).reshape(720, 1280).astype(int)


res, sheet = {}, []
for name, src, v, t in json.load(open("shots/ws-check/items2.json")):
    a = glob.glob("scout/ws-check/wscheck-%s-polluted/*.jpg" % name)
    b = glob.glob("scout/ws-check/wscheck-%s-clean/*.jpg" % name)
    if not (a and b):
        continue
    d = np.abs(load(a[0]) - load(b[0]))
    tiles = [d[y:y + 180, x:x + 320].mean() for y in range(0, 720, 180) for x in range(0, 1280, 320)]
    res[name] = {"src": src, "t": t, "mean_dY": round(float(d.mean()), 2), "pct_gt8": round(float((d > 8).mean() * 100), 2),
                 "max_tile_dY": round(float(max(tiles)), 2), "polluted": a[0], "clean": b[0]}
    print("%-8s mean %5.2f  >8 %5.2f%%  max tile %5.2f" % (name, res[name]["mean_dY"], res[name]["pct_gt8"], res[name]["max_tile_dY"]))
    sheet += ["%s@0:%s polluted" % (a[0], name), "%s@0:%s clean" % (b[0], name)]
json.dump(res, open("review/checks/ws-polluted-vs-clean2.json", "w"), indent=1)
if sheet:
    subprocess.run([sys.executable, "tools/sheet.py", "review/checks/ws-polluted-vs-clean2.jpg", "2"] + sheet, check=True)
