#!/usr/bin/env python3
"""comp14.py [snap] - chapter 14 comps. The broadcast layouts draw a real-time wall clock (BC_WallClock) bottom
right even with cg_draw2D 0: it is masked here (each column interpolated between the rows above and below it).
The three r_forceAutoExposure cvars of the takes go on the cvar strip (pills)."""
import os, sys
import numpy as np
sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tmp", "kit-git", "comp"))
import showcomp as S  # noqa: E402
T = "/mnt/500ssd/showcase/takes/14-spectator"
O = "/mnt/500ssd/showcase/comp/14-spectator"
# round 8c: r_znear 4 retakes (edge-chip net z-fight on the far wall) staged on /home while the SSD is at 15 GB
if os.environ.get("COMP14_V2"):
    T = "/home/j0n3/showcase/overflow/takes/14-spectator"
    O = "/home/j0n3/showcase/overflow/comp/14-spectator"
X0, X1, Y0, Y1 = 2360, 2552, 1400, 1432       # the wall clock (2375-2538 x 1410-1421) plus its shadow


class NoClock(S.Clip):
    def __init__(self, base):
        self.base, self.duration = base, base.duration

    def frame(self, t):
        f = self.base.frame(t)
        top = f[Y0 - 1, X0:X1].astype(np.float32)
        bot = f[min(Y1, S.H - 1), X0:X1].astype(np.float32)
        w = np.linspace(0, 1, Y1 - Y0, dtype=np.float32)[:, None, None]
        f[Y0:Y1, X0:X1] = (top[None] * (1 - w) + bot[None] * w + 0.5).astype(np.uint8)
        return f


PILLS = [(0.0, "r_forceAutoExposure 1 · min -2 · max 5")]
v = lambda name, st, d: NoClock(S.VideoClip("%s/%s/on.mkv" % (T, name), start=st, duration=d))
if os.environ.get("COMP14_V2"):
    jobs = {
        "14a-split-v2": S.pill(v("14a2-split", 0.0, 4.0), PILLS),
        "14b-exposure_flicker-v2": S.pill(S.flicker(v("14b2-split-before", 0.6, 4.0), v("14a2-split", 0.6, 4.0), period=0.8, cycles=3,
                                                    duration=4.0, labels=("ONE EXPOSURE", "EACH VIEW ITS OWN")), PILLS),
        "14c-pip_wipe-v2": v("14c3-pip-wipe", 0.0, 4.5),
        "14z-cost_footer-v4": S.footer(v("14a2-split", 3.5, 2.5), cost="second view: pip +1.9 ms \u00b7 split \u22121.0 ms",
                                       default="off", mode="live", note="split = two half-width views \u00b7 RTX 4070 \u00b7 1440p"),
    }
else:
    jobs = {
        "14a-split": S.pill(v("14a-split", 0.0, 4.0), PILLS),
        "14b-exposure_flicker": S.pill(S.flicker(v("14b-split-before", 0.6, 4.0), v("14a-split", 0.6, 4.0), period=0.8, cycles=3,
                                                 duration=4.0, labels=("ONE EXPOSURE", "EACH VIEW ITS OWN")), PILLS),
        "14c-pip_wipe": v("14c2-pip-wipe", 0.0, 4.5),
    }
os.makedirs(O, exist_ok=True)
os.makedirs(os.path.join(ROOT, "review/comp/14-spectator"), exist_ok=True)
for name, c in jobs.items():
    if len(sys.argv) > 1:
        S.snap(c, 1.2, os.path.join(ROOT, "review/checks/%s.jpg" % name))
    else:
        S.render(c, "%s/%s.mov" % (O, name), proxy=os.path.join(ROOT, "review/comp/14-spectator/%s.mp4" % name), quiet=True)
