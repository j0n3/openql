#!/usr/bin/env python3
"""cam_probe.py - find camera positions with a clear view, by tracing in the game (dc trace).

  cam_probe.py <demo> <t> <subject x,y,z> <shooter x,y,z> [--radii 180,260,360] [--heights 30,140,280] [--map-look look]

Candidates on rings around the subject (16 directions x radii x heights). A candidate passes when it is
not inside a solid, sees the subject and the shooter (fraction >= 0.98), and has 40 u of free space behind
and to each side (so the near plane does not clip a wall).  Prints the passing ones with the angle of the
view to the shot line (90 = a true side view).  One game launch.
"""
import argparse, math, os, re, subprocess, sys

ap = argparse.ArgumentParser()
ap.add_argument("demo"); ap.add_argument("t"); ap.add_argument("subject"); ap.add_argument("shooter")
ap.add_argument("--radii", default="180,260,360"); ap.add_argument("--heights", default="30,140,280")
a = ap.parse_args()
S = [float(v) for v in a.subject.split(",")]; P = [float(v) for v in a.shooter.split(",")]
shot = math.atan2(S[1] - P[1], S[0] - P[0])
f = lambda v: "%.0f,%.0f,%.0f" % tuple(v)
cands, cmds = [], []
for r in [float(x) for x in a.radii.split(",")]:
    for h in [float(x) for x in a.heights.split(",")]:
        for k in range(16):
            y = k * math.pi / 8
            C = [S[0] + r * math.cos(y), S[1] + r * math.sin(y), S[2] + h]
            d = [C[i] - S[i] for i in range(3)]; n = math.sqrt(sum(x * x for x in d)); u = [x / n for x in d]
            side = [-math.sin(y), math.cos(y), 0]
            tests = [(C, S), (C, P), (C, [C[i] + 40 * u[i] for i in range(3)]),
                     (C, [C[i] + 40 * side[i] for i in range(3)]), (C, [C[i] - 40 * side[i] for i in range(3)])]
            cands.append((r, h, k, C, y))
            cmds += ["dc trace %s %s" % (f(p), f(q)) for p, q in tests]
here = os.path.dirname(os.path.abspath(__file__))
out = subprocess.run([sys.executable, os.path.join(here, "shoot.py"), "console", a.demo, a.t] + cmds,
                     capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=900).stdout
res = [(float(m.group(1)), int(m.group(2))) for m in re.finditer(r"dc trace ([\d.]+) \S+ \S+ \S+ (\d)", out)]
if len(res) != len(cmds):
    sys.exit("got %d trace results for %d commands:\n%s" % (len(res), len(cmds), out[-2000:]))
ok = []
for i, (r, h, k, C, y) in enumerate(cands):
    t = res[5 * i:5 * i + 5]
    if any(s for _, s in t) or t[0][0] < 0.98 or t[1][0] < 0.98 or min(x for x, _ in t[2:]) < 1.0:
        continue
    ang = abs((math.degrees(y - shot) + 180) % 360 - 180)
    ok.append((abs(90 - ang), r, h, f(C), round(ang)))
ok.sort()
print("%d of %d candidates clear (subject %s, shooter %s)" % (len(ok), len(cands), a.subject, a.shooter))
for dev, r, h, c, ang in ok:
    print("  cam %-18s r %3.0f h %3.0f  angle to shot %3d" % (c, r, h, ang))
