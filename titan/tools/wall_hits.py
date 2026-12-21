#!/usr/bin/env python3
"""wall_hits.py MAP [MAP...] - rocket impacts on walls in my own demos (index_raw): the rocket flew level
(|dz| < 0.2 of its speed), so it hit a vertical surface; nothing else exploded from 1.0 s before to 0.6 s after
(a fresh impact on a cut or toggle frame diverges even with com_seed). Prints demo, time, point, direction."""
import bisect, glob, json, math, os, sys
out = []
for m in sys.argv[1:]:
    for f in sorted(glob.glob("/mnt/4TB/ioquakelive-videos/index_raw/*-j0n3-%s-*.jsonl" % m)):
        mis, ev = {}, []
        for l in open(f):
            if '"missile"' in l:
                e = json.loads(l); mis.setdefault(e["n"], e)
            elif '"miss"' in l or '"hit"' in l:
                e = json.loads(l); ev.append(e)
        ts = sorted(o["t"] for o in ev)
        for e in ev:
            if e["e"] != "miss" or e.get("w") != 5 or e["n"] not in mis:
                continue
            d = mis[e["n"]]["d"]; sp = math.sqrt(sum(x * x for x in d)) or 1
            if abs(d[2]) / sp > 0.2:
                continue
            if bisect.bisect_right(ts, e["t"] + 600) - bisect.bisect_left(ts, e["t"] - 1000) > 1:
                continue
            out.append((m, os.path.basename(f)[:-6], round(e["t"] / 1000, 3), e["o"], [round(x / sp, 2) for x in d]))
for r in out:
    print(*r)
print(len(out), "candidates")
