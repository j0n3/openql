#!/usr/bin/env python3
"""scout_sun.py SPEC T SUN_YAW SUN_ELEV [N] - ch08 sun shaft scouting: N player positions spread over the demo
(from index_raw), three yaws round the sun each, r_sunShaftsDebug 1 (shafts only, grey) and a normal still of the
same view. Stills go to scout/<chapter>/<spec id>/."""
import json, math, os, subprocess, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec_p, t, syaw, selev = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4])
n = int(sys.argv[5]) if len(sys.argv) > 5 else 8
spec = json.load(open(spec_p))
demo = os.path.basename(spec["demo"]).rsplit(".", 1)[0]
pts = []
for line in open("/mnt/4TB/ioquakelive-videos/index_raw/%s.jsonl" % demo):
    if '"snap"' not in line:
        continue
    e = json.loads(line)
    o = e["o"]
    if all(math.dist(o, p) > 350 for p in pts):
        pts.append(o)
step = max(1, len(pts) // n)
pts = pts[::step][:n]
cams, legend = [], []
for i, o in enumerate(pts):
    for dy in (-30, 0, 30):
        pos = "%d,%d,%d" % (o[0], o[1], o[2] + 26)
        ang = "%.1f,%.1f,0" % (-min(60, selev * 0.6), syaw + dy)
        c = "dc move 0 99999 %s %s 90 linear %s" % (pos, pos, ang)
        cams += ["set r_sunShaftsDebug 1; " + c, "set r_sunShaftsDebug 0; " + c]
        legend += [(i, pos, ang, "debug"), (i, pos, ang, "normal")]
json.dump(legend, open(os.path.join(ROOT, "tmp", "scout_sun-%s.json" % spec["id"]), "w"))
a = []
for c in cams:
    a += ["--cam", c]
sys.exit(subprocess.call(["timeout", "2400", sys.executable, "-I", os.path.join(ROOT, "tools/shoot.py"), "still", spec_p,
                          list(spec["variants"])[0], t] + a))
