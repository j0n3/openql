"""Second unit, three-state round: re-measure every step on the build-next takes.

For each comparison: floor = the subject-on variant against its own launch-to-launch repeat
("-nextb", same build, same com_seed); STOCK step = STOCK vs OPENQL (subject off);
subject step = OPENQL vs OPENQL + subject.  |dY| on luma at 1280x720 (as review/checks/stock/steps/).
Frames are read in one streamed ffmpeg pass per file (select=), never a whole video in memory.

A subject step is flagged when its mean |dY| is under 2x the floor mean (plan.md honesty rule).
Retribution (11b, 11c) reuses b27665d3 seed takes with no repeat variant: its floor is the
same-build still floor of review/checks/stock/retribution-fixcheck/result.json (max 0.72).

usage: python3 steps_v5.py   -> review/checks/stock/steps/steps-next.json + steps-next.md
"""
import json, subprocess, sys
import numpy as np

O = "/home/j0n3/showcase/overflow-2u/takes"
T = "/mnt/500ssd/showcase/takes"
OUTJ = "/home/j0n3/showcase/review/checks/stock/steps/steps-next.json"
OUTM = "/home/j0n3/showcase/review/checks/stock/steps/steps-next.md"
RETRIB_FLOOR = 0.72

_cache = {}
def frames(p, idx):
    """Each frame by an accurate seek (-ss before -i decodes from the previous keyframe, GOP 60)."""
    key = (p, tuple(idx))
    if key in _cache:
        return _cache[key]
    out = []
    for i in idx:
        cmd = ["ffmpeg", "-v", "error", "-threads", "4", "-ss", f"{i / 60:.5f}", "-i", p,
               "-vf", "scale=1280:720", "-frames:v", "1", "-pix_fmt", "gray", "-f", "rawvideo", "-"]
        b = subprocess.run(cmd, capture_output=True).stdout
        if len(b) != 1280 * 720:
            raise SystemExit(f"{p}: frame {i}: got {len(b)} bytes")
        out.append(np.frombuffer(b, np.uint8).reshape(720, 1280).astype(np.float32))
    _cache.clear(); _cache[key] = out
    return out

def m(a, b, fr, fb=None, crop=None):
    fa = frames(a, fr); fa = [x.copy() for x in fa]
    fbb = frames(b, fb or fr)
    res = []
    for x, y in zip(fa, fbb):
        d = np.abs(x - y)
        if crop:
            x0, y0, x1, y1 = crop
            d = d[y0:y1, x0:x1]
        res.append((float(d.mean()), float(100 * (d > 8).mean()), float(np.percentile(d, 99))))
    r = np.array(res)
    return {"mean": [round(v, 2) for v in r[:, 0]], "px_gt8": [round(v, 1) for v in r[:, 1]],
            "p99": [round(v, 1) for v in r[:, 2]], "frames": fr}

def n(ch, shot, var, s="next"): return f"{O}/{ch}/{shot}/{var}-{s}.mkv"
def st(ch, shot): return f"{O}/{ch}/{shot}-stock/stock.mkv"

R = {}
def comp(key, floor, stock, subjects, label=""):
    print("measured", key, flush=True)
    R[key] = {"floor": floor, "stock": stock, "subjects": subjects, "label": label}

F4 = [60, 120, 180, 240]
# 03 soft sprites (freeze + TV zoom); loupe crop = the 03b loupe path (2560 coords /2)
c03 = ("03-sprites", "03a-softsprites-zoom")
LOUPE03 = (376, 345, 785, 797)
comp("03 r_softSprites (full frame)", m(n(*c03, "ss1"), n(*c03, "ss1", "nextb"), F4),
     m(st("03-sprites", "03a2-softsprites-toggle"), n(*c03, "ss0"), F4),
     {"r_softSprites 0->1": m(n(*c03, "ss0"), n(*c03, "ss1"), F4)})
comp("03 r_softSprites (loupe region)", m(n(*c03, "ss1"), n(*c03, "ss1", "nextb"), [90, 150, 210], crop=LOUPE03),
     m(st("03-sprites", "03a2-softsprites-toggle"), n(*c03, "ss0"), [90, 150, 210], crop=LOUPE03),
     {"r_softSprites 0->1": m(n(*c03, "ss0"), n(*c03, "ss1"), [90, 150, 210], crop=LOUPE03)})
# 04 LUT grid
nl = n("04-grading", "04a-lut-grid-nolut", "nolut")
F3_ = [60, 120, 180]
luts = ["bleach_bypass", "filmic", "golden", "gritty", "natural", "punchy", "quake", "steel", "teal_orange"]
comp("04 r_filmLut", m(nl, n("04-grading", "04a-lut-grid-nolut", "nolut", "nextb"), F3_),
     m(st("04-grading", "04a-lut-grid"), nl, F3_),
     {f"no LUT -> {l}": m(nl, n("04-grading", "04a-lut-grid", "lut_" + l), F3_) for l in luts})
# 05a cg_lightFx chase (0.25x)
c = ("05-lights", "05a5-chase-lightfx-3s"); F5 = [60, 120, 180, 240, 300]
comp("05a cg_lightFx", m(n(*c, "on"), n(*c, "on", "nextb"), F5), m(st(*c), n(*c, "off"), F5),
     {"cg_lightFx 0->1": m(n(*c, "off"), n(*c, "on"), F5)})
# 05c volumetric: the ramp take orbits, so the subject is measured on the static 05c5 toggle take
c = ("05-lights", "05c4-freeze-volumetric-clean")
tg = n("05-lights", "05c5-volumetric-toggle-clean", "toggle")
comp("05c r_dlightVolumetric", m(n(*c, "ramp"), n(*c, "ramp", "nextb"), [10, 24, 36, 200, 260]),
     m(st(*c), n(*c, "ramp"), [10, 24, 36]),
     {"volumetric 0<->1 (05c5 static toggle, frames 60.. vs 120..)": m(tg, tg, [60, 66, 72], [120, 126, 132]),
      "same state, same take (05c5 frames 120.. vs 150..)": m(tg, tg, [120, 126, 132], [150, 156, 162])})
# 06b smoke grid
c = ("06-smoke", "06b3-smoke-cold")
comp("06b cg_smoke", m(n(*c, "s1"), n(*c, "s1", "nextb"), F4), m(st(*c), n(*c, "s0"), F4),
     {"cg_smoke 0->1": m(n(*c, "s0"), n(*c, "s1"), F4), "cg_smoke 0->2": m(n(*c, "s0"), n(*c, "s2"), F4),
      "cg_smoke 1->2": m(n(*c, "s1"), n(*c, "s2"), F4)})
# 06c turbulence
c = ("06-smoke", "06c-turbulence-flicker-clean")
comp("06c r_smokeTurbulence", m(n(*c, "turb1"), n(*c, "turb1", "nextb"), F4), m(st(*c), n(*c, "turb0"), F4),
     {"r_smokeTurbulence 0->1": m(n(*c, "turb0"), n(*c, "turb1"), F4)})
# 07a AO (OPENQL = r_ao 0, contact shadows at default)
c = ("07-screenspace", "07a2-ao-contact-clean")
noao = n("07-screenspace", "07a2b-ao-contact-split-clean", "noao")
comp("07a r_ao", m(n(*c, "on"), n(*c, "on", "nextb"), F4), m(st(*c), noao, F4),
     {"r_ao 0->2": m(noao, n(*c, "on"), F4)})
# 07d TAA (full frame + the loupe region during the loupe window)
c = ("07-screenspace", "07d-taa-pan-clean")
LOUPE07 = (11, 76, 395, 415)
comp("07d r_taa (full frame)", m(n(*c, "taa1"), n(*c, "taa1", "nextb"), F3_), m(st(*c), n(*c, "taa0"), F3_),
     {"r_taa 0->1": m(n(*c, "taa0"), n(*c, "taa1"), F3_)})
comp("07d r_taa (loupe region)", m(n(*c, "taa1"), n(*c, "taa1", "nextb"), [160, 190, 220], crop=LOUPE07),
     m(st(*c), n(*c, "taa0"), [160, 190, 220], crop=LOUPE07),
     {"r_taa 0->1": m(n(*c, "taa0"), n(*c, "taa1"), [160, 190, 220], crop=LOUPE07)})
# 07e SSGI
c = ("07-screenspace", "07e-ssgi-rack-clean")
comp("07e r_ssgi", m(n(*c, "ssgi1"), n(*c, "ssgi1", "nextb"), F4), m(st(*c), n(*c, "ssgi0"), F4),
     {"r_ssgi 0->1": m(n(*c, "ssgi0"), n(*c, "ssgi1"), F4)})
# 11b / 11c retribution (reused seed takes)
fl = {"mean": [RETRIB_FLOOR], "px_gt8": [None], "p99": [None], "frames": "retribution-fixcheck stills"}
tb = f"{T}/11-lava/11b2-lava-grid-clean"
comp("11b r_lava", fl, m(st("11-lava", "11b2-lava-grid-clean"), f"{tb}/lava0.mkv", F4),
     {"r_lava 0->1": m(f"{tb}/lava0.mkv", f"{tb}/lava1.mkv", F4), "r_lava 0->3": m(f"{tb}/lava0.mkv", f"{tb}/lava3.mkv", F4)})
th = f"{T}/11-lava/11c-heathaze-flicker-clean"
comp("11c r_heatHaze", fl, m(st("11-lava", "11c-heathaze-flicker-clean"), f"{th}/off.mkv", F4),
     {"r_heatHaze 0->1": m(f"{th}/off.mkv", f"{th}/on.mkv", F4)})
# 11d caustics
c = ("11-lava", "11d3-caustics-flicker-3s")
comp("11d r_caustics", m(n(*c, "on"), n(*c, "on", "nextb"), F4), m(st(*c), n(*c, "off"), F4),
     {"r_caustics 0->1": m(n(*c, "off"), n(*c, "on"), F4)})

json.dump(R, open(OUTJ, "w"), indent=1)
L = ["# Three-state steps on build-next (second unit, rough-v4)", "",
     "|dY| luma at 1280x720. floor = subject-on take vs its launch-to-launch repeat (same build, com_seed 1). "
     "ratio = min subject mean / max floor mean. FLAG = ratio < 2.", "",
     "| comparison | floor mean (max) | STOCK step mean | subject step | subject mean (min-max) | px>8 % | ratio | verdict |",
     "|---|---|---|---|---|---|---|---|"]
flags = []
for k, v in R.items():
    fmax = max(x for x in v["floor"]["mean"] if x is not None)
    smean = f"{min(v['stock']['mean']):.1f}-{max(v['stock']['mean']):.1f}"
    for sk, sv in v["subjects"].items():
        ratio = min(sv["mean"]) / max(fmax, 1e-6)
        same = sk.startswith("same state")
        verdict = "floor check" if same else ("FLAG" if ratio < 2 else "ok")
        if verdict == "FLAG":
            flags.append(f"{k}: {sk}")
        L.append(f"| {k} | {fmax:.2f} | {smean} | {sk} | {min(sv['mean']):.2f}-{max(sv['mean']):.2f} | "
                 f"{min(sv['px_gt8']):.1f}-{max(sv['px_gt8']):.1f} | {ratio:.1f}x | {verdict} |")
L += ["", "Flagged: " + ("; ".join(flags) if flags else "none")]
open(OUTM, "w").write("\n".join(L) + "\n")
print("\n".join(L))
