#!/usr/bin/env python3
"""track_specks.py TAKE START DUR - dark specks on bright ground (lamp insects) at 30 fps, linked into tracks
(nearest within 90 px). Prints the longest tracks; writes tmp/specks-<take>.json for a loupe to follow."""
import json, os, subprocess, sys
import numpy as np
from scipy import ndimage
T, t0, dur = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
FPS = 30
r = subprocess.run(['ffmpeg', '-v', 'error', '-ss', str(t0), '-i', T, '-t', str(dur), '-vf', 'fps=%d' % FPS, '-f', 'rawvideo',
                    '-pix_fmt', 'gray', '-'], capture_output=True).stdout
fr = np.frombuffer(r, np.uint8).reshape(-1, 1440, 2560)
dets = []
for a in fr:
    s = a[::2, ::2].astype(float)
    b = ndimage.median_filter(s, 9)
    m = ((b - s) > 18) & (b > 110)
    lab, n = ndimage.label(m)
    d = []
    for sl, sz in zip(ndimage.find_objects(lab), ndimage.sum(m, lab, range(1, n + 1))):
        if 2 <= sz <= 60:
            y = sl[0].start + sl[0].stop; x = sl[1].start + sl[1].stop
            if 150 < y < 1300 and 300 < x < 2300:
                d.append((x, y))
    dets.append(d)
tracks, live = [], []
for i, d in enumerate(dets):
    used, nl = set(), []
    for tr in live:
        lx, ly = tr[-1][1:]
        best = min(((abs(x - lx) + abs(y - ly), j) for j, (x, y) in enumerate(d) if j not in used), default=None)
        if best and best[0] < 90:
            used.add(best[1]); tr.append((i, *d[best[1]])); nl.append(tr)
        elif i - tr[-1][0] <= 3:
            nl.append(tr)
        else:
            tracks.append(tr)
    for j, (x, y) in enumerate(d):
        if j not in used:
            nl.append([(i, x, y)])
    live = nl
tracks += live
tracks.sort(key=lambda tr: -(tr[-1][0] - tr[0][0]))
for tr in tracks[:6]:
    print("frames %d..%d (%.2f-%.2f s) n=%d start %s end %s" % (tr[0][0], tr[-1][0], t0 + tr[0][0] / FPS, t0 + tr[-1][0] / FPS, len(tr), tr[0][1:], tr[-1][1:]))
json.dump({"t0": t0, "fps": FPS, "tracks": tracks[:6]}, open("/home/j0n3/showcase/tmp/specks-%s.json" % os.path.basename(os.path.dirname(T)), "w"))
