#!/usr/bin/env python3
"""grid10b.py - chapter 10b: four director moves side by side (orbit, vertigo, rack, freeze), 3 s each, from takes
already shot. Masters to /mnt/500ssd/showcase/comp/10-director, proxy to review/comp/10-director."""
import os, sys
sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tmp", "kit-git", "comp"))
import showcomp as S  # noqa: E402
T = "/mnt/500ssd/showcase/takes"
cells = [(T + "/00-cold/00b-orbit-ends-v2/L9-grade.mkv", 5.0, "dc orbit"),
         (T + "/00-cold/00b-orbit-ends-v2/L9-grade.mkv", 17.0, "dc vertigo"),
         (T + "/09-edgechips/09e4-rack-daylight/on.mkv", 0.0, "dc rack"),
         (T + "/12-blood/12a2-railkill-freeze/on--r7.mkv", 1.0, "dc freeze + orbit")]
g = S.Grid([S.VideoClip(p, start=s, duration=3.0) for p, s, _ in cells], labels=[l for *_, l in cells], cols=2,
           duration=3.0, intro=False)
out = "/mnt/500ssd/showcase/comp/10-director/10b-moves_grid.mov"
if len(sys.argv) > 1:
    S.snap(g, float(sys.argv[1]), os.path.join(ROOT, "review/checks/10b-test.jpg"))
else:
    S.render(g, out, proxy=os.path.join(ROOT, "review/comp/10-director/10b-moves_grid.mp4"))
