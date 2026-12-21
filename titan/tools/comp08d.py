#!/usr/bin/env python3
"""comp08d.py [snap T...] - 08d3 lamp insects: pills over the take; from the ON point a 4x inset loupe whose
source follows one moth frame by frame, so the bubble shows it fluttering.

The moth positions come from the probe cgame (build-insects, cg_lampInsectsLog) on the same take: the insects
move as a function of the lamp, the insect and the time only, so the stock take and the probe agree. They are
projected with the shot's camera path (dronecomp.Path: dc key + dc look) into tmp/moths-08d3.json; logged
frame f-1 is take frame f (checked against the specks detected in the take: ~10 px)."""
import json, os, sys
sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tmp", "kit-git", "comp"))
import showcomp as S  # noqa: E402
T = "/mnt/500ssd/showcase/takes/08-lights/08d3-insects-lamp/on.mkv"
ON = 2.25
F0 = int(round(ON * 60))
R, Z, PLACE = 300, 4.0, (S.M + 330, 820)
d = json.load(open(os.path.join(ROOT, "tmp", "moths-08d3.json")))
tr = {int(j): {t[0] + 1: t[1] for t in v if t[1]} for j, v in d["tracks"].items()}


def inside(p, m=90, top=90):
    return p and m < p[0] < S.W - m and top < p[1] < S.H - m and p[2] > 8


def good(p):  # well in frame and clear of the lamp fixture (top of the frame)
    return inside(p, 220, 340)


# frames where a moth is clear, grouped into runs (short gaps bridged, short runs dropped): the loupe shows
# only then, growing in and out at each run's ends
pick = {}
cur = 1
for f in range(F0, 360):
    if not good(tr[cur].get(f)):
        alt = [j for j in tr if j != cur and good(tr[j].get(f))]
        if alt:
            cur = alt[0]
    if good(tr[cur].get(f)):
        pick[f] = tr[cur][f]
runs, a = [], None
for f in range(F0, 361):
    if f in pick and a is None:
        a = f
    if f not in pick and a is not None:
        if runs and a - runs[-1][1] <= 9:
            runs[-1][1] = f
        else:
            runs.append([a, f])
        a = None
runs = [r for r in runs if r[1] - r[0] >= 24]
parts, t = [], F0
parts.append(S.VideoClip(T, start=0, duration=ON))
for a, b in runs:
    if a > t:
        parts.append(S.VideoClip(T, start=t / 60.0, duration=(a - t) / 60.0))
    last, keys = None, []
    for f in range(a, b):
        last = pick.get(f, last) or last
        if last:
            keys.append(((f - a) / 60.0, float(last[0]), float(last[1]), R, Z))
    parts.append(S.Loupe(S.VideoClip(T, start=a / 60.0, duration=(b - a) / 60.0), keyframes=keys,
                         duration=(b - a) / 60.0, mode="inset", place=PLACE))
    t = b
if t < 360:
    parts.append(S.VideoClip(T, start=t / 60.0, duration=(360 - t) / 60.0))
print("loupe runs (s):", [(round(a / 60, 2), round(b / 60, 2)) for a, b in runs])
seq = S.sequence(parts)
c = S.pill(seq, [(0, "cg_lampInsects 0"), (2.0, "cg_lampInsects 1")])
if len(sys.argv) > 2 and sys.argv[1] == "snap":
    for t in sys.argv[2:]:
        S.snap(c, float(t), os.path.join(ROOT, "review/checks/08d3-loupe-%s.jpg" % t))
else:
    S.render(c, "/mnt/500ssd/showcase/comp/08-lights/08d3-insects_loupe.mov",
             proxy=os.path.join(ROOT, "review/comp/08-lights/08d3-insects_loupe.mp4"))
