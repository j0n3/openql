"""Second unit, three-state round: comps for 03/04/05/06/07/11 (rough-v4 cuts).

OPENQL / subject takes: build-next (3e5b7943 lava fix + 2358b389 edge-chip net fix), com_seed 1,
suffix "-next" under overflow-2u/takes.  STOCK takes: tools/looks/stock.json (build-independent).
Retribution lava (11b2, 11c) reuses the b27665d3 seed takes (verified unchanged by the lava fix).

Memory (the previous run was OOM-killed on the 11-clip LUT grid: 8 forked workers x 11
uncapped HEVC decoders): decoders get -threads 2, encoders -threads 4, and each job sets
its own worker count (grids 2).

usage: python3 comp_v5.py [job ...]      (no job = all)
       SNAP=0.2,2.5 python3 comp_v5.py job   (stills into overflow-2u/review/snaps, no render)
"""
import os, sys
sys.path.insert(0, "/home/j0n3/showcase/overflow-2u/kit-2u/comp")
import showcomp as sc
from PIL import Image, ImageDraw

# ---- memory caps (local patch, showcomp itself unchanged) ----
def _open(self, idx):
    self._close()
    vf = (f"fps={self.fps},scale={sc.W}:{sc.H}:flags=lanczos:force_original_aspect_ratio=increase:"
          f"in_color_matrix={self.matrix},crop={sc.W}:{sc.H}")
    cmd = ["ffmpeg", "-v", "error", "-threads", "2", "-filter_threads", "1",
           "-ss", f"{self.start + idx / self.fps:.5f}", "-i", self.path,
           "-vf", vf, "-pix_fmt", "rgb24", "-f", "rawvideo", "-"]
    self.proc = sc.subprocess.Popen(cmd, stdout=sc.subprocess.PIPE, bufsize=0)
    self.next_idx, self.eof = idx, False
sc.VideoClip._open = _open
_enc = sc._enc_cmds
def _enc_capped(out, proxy, *a, **k):
    cmd = _enc(out, proxy, *a, **k)
    res = []
    for x in cmd:
        if x in (out, proxy):
            res += ["-threads", "4"]
        res.append(x)
    return ["ffmpeg", "-filter_threads", "2"] + res[1:]
sc._enc_cmds = _enc_capped

T = "/mnt/500ssd/showcase/takes"            # older seed takes (b27665d3), retribution reuse only
O = "/home/j0n3/showcase/overflow-2u/takes"  # STOCK takes + build-next takes
OUT = "/home/j0n3/showcase/overflow-2u/comp"
PX = "/mnt/500ssd/showcase/review-2u/comp"
SNAPS = "/home/j0n3/showcase/overflow-2u/review/snaps"
ST, OQ = ("stock", "STOCK"), ("openql", "OPENQL")
def on(x): return ("on", "OPENQL + " + x)
def V(p, start=0.0, d=None): return sc.VideoClip(p, start=start, duration=d)
def S(chap, shot): return f"{O}/{chap}/{shot}-stock/stock.mkv"
def N(chap, shot, var): return f"{O}/{chap}/{shot}/{var}-next.mkv"

def F3(paths, subj, period, cycles, start=0.0, holds=None):
    """Full cycle STOCK -> OPENQL -> OPENQL + subj, `cycles` times."""
    d = period * sum(holds or [1, 1, 1]) * cycles
    return sc.FlickerN([V(p, start, d) for p in paths], [ST, OQ, on(subj)], period, cycles, d, holds)

def F3s(paths, subj, period, pairs, stock_s=0.6, start=0.0):
    """STOCK once (stock_s), then OPENQL <-> OPENQL + subj `pairs` times: for shots where the
    STOCK step is obvious (lava, grade, smoke; director's decision: no extra second per state)."""
    d = stock_s + period * 2 * pairs
    a, b, c = (V(p, start, d) for p in paths)
    clips = [a] + [b, c] * pairs
    states = [ST] + [OQ, on(subj)] * pairs
    holds = [stock_s / period] + [1.0] * (2 * pairs)
    return sc.FlickerN(clips, states, period, 1, d, holds)

def legend_png(path, lines):
    im = Image.new("RGB", (sc.W, sc.H), sc.INK); d = ImageDraw.Draw(im)
    y = sc.H // 2 - 330
    for txt, size, col in lines:
        f = sc.font(True, size); sc.draw_text(d, sc.W // 2, y, txt, f, col, anchor="m"); y += int(size * 1.6)
    im.save(path)
def lab(kind, text): return {"kind": kind, "text": text}

jobs, workers = {}, {}
# ---- 03 sprites (okremix freeze + TV zoom) ----
Z03 = [S("03-sprites", "03a2-softsprites-toggle"), N("03-sprites", "03a-softsprites-zoom", "ss0"), N("03-sprites", "03a-softsprites-zoom", "ss1")]
jobs["03-sprites/03a3-softsprites_flicker3-next"] = lambda: F3(Z03, "r_softSprites", 0.55, 3)
def loupe03():
    f = F3(Z03, "r_softSprites", 0.5, 2, start=1.25)
    keys = [(0, 1250, 1010, 320, 2.5), (0.6, 1230, 1060, 320, 2.5), (1.58, 1150, 1205, 320, 2.5), (2.5, 1100, 1250, 320, 2.5), (3.0, 1073, 1274, 320, 2.5)]
    return sc.loupe(f, keyframes=keys, duration=3.0, mode="inset", place=(2000, 420))
jobs["03-sprites/03b3-softsprites_loupe3-next"] = loupe03
# ---- 04 grading (grid: STOCK, OPENQL no LUT, 9 tables, legend) ----
def grid04():
    lp = f"{OUT}/04-grading/04a3-legend-next.png"
    legend_png(lp, [("r_filmLut", 300, sc.LIME), ("10 colour tables", 190, sc.OFFWHITE), ("neutral = no change, not shown", 120, (150, 152, 158))])
    luts = ["bleach_bypass", "filmic", "golden", "gritty", "natural", "punchy", "quake", "steel", "teal_orange"]
    clips = [S("04-grading", "04a-lut-grid"), N("04-grading", "04a-lut-grid-nolut", "nolut")] + [N("04-grading", "04a-lut-grid", "lut_" + l) for l in luts]
    labels = [lab("stock", "STOCK"), lab("openql", "OPENQL")] + [lab("on", "+ " + l.replace("_", " ")) for l in luts]
    cl = [sc.clip(c, 3.5) for c in clips] + [sc.StillClip(lp, 3.5, "none")]
    return sc.Grid(cl, labels + [None], 4, 6, 3.5, intro=False)
jobs["04-grading/04a3-lut_grid4x3-next"] = grid04; workers["04-grading/04a3-lut_grid4x3-next"] = 2
# ---- 05 lights ----
jobs["05-lights/05a5-lightfx_flicker3-next"] = lambda: F3([S("05-lights", "05a5-chase-lightfx-3s"), N("05-lights", "05a5-chase-lightfx-3s", "off"), N("05-lights", "05a5-chase-lightfx-3s", "on")], "cg_lightFx", 0.75, 2, start=1.0)
def freeze05():
    c = sc.cut([S("05-lights", "05c4-freeze-volumetric-clean"), N("05-lights", "05c4-freeze-volumetric-clean", "ramp")], [0.0, 0.0], [1.0, 4.6])
    c = sc.states(c, [(0, ST), (1.0, OQ), (1.65, on("volumetric light"))])
    return sc.pill(c, [(1.0, "r_dlightVolumetricStrength 0"), (1.65, "r_dlightVolumetricStrength 0 -> 0.07"), (4.65, "r_dlightVolumetricStrength 0.07")])
jobs["05-lights/05c6-volumetric_ramp3-next"] = freeze05
# ---- 06 smoke (STOCK step obvious: grid unchanged length, flicker shows STOCK once) ----
jobs["06-smoke/06b4-smoke_grid3-next"] = lambda: sc.Grid([sc.clip(S("06-smoke", "06b3-smoke-cold"), 5.5)] + [sc.clip(N("06-smoke", "06b3-smoke-cold", f"s{i}"), 5.5) for i in range(3)],
    [lab("stock", "STOCK"), lab("openql", "OPENQL · cg_smoke 0"), lab("on", "OPENQL + cg_smoke 1"), lab("on", "OPENQL + cg_smoke 2")], 2, 6, 5.5, intro=False)
workers["06-smoke/06b4-smoke_grid3-next"] = 3
jobs["06-smoke/06c3-turbulence_flicker3-next"] = lambda: F3s([S("06-smoke", "06c-turbulence-flicker-clean"), N("06-smoke", "06c-turbulence-flicker-clean", "turb0"), N("06-smoke", "06c-turbulence-flicker-clean", "turb1")], "r_smokeTurbulence", 0.55, 4)
jobs["06-smoke/06c-turbulence_heat-next"] = lambda: sc.pill(sc.heat(N("06-smoke", "06c-turbulence-flicker-clean", "turb0"), N("06-smoke", "06c-turbulence-flicker-clean", "turb1"), 1.0, 5.0), [(0, "r_smokeTurbulence 0 -> 1")])
# ---- 07 screen space ----
jobs["07-screenspace/07a3-ao_flicker3-next"] = lambda: F3([S("07-screenspace", "07a2-ao-contact-clean"), N("07-screenspace", "07a2b-ao-contact-split-clean", "noao"), N("07-screenspace", "07a2-ao-contact-clean", "on")], "r_ao", 0.55, 3)
jobs["07-screenspace/07a2-ao_heat-next"] = lambda: sc.pill(sc.heat(N("07-screenspace", "07a2b-ao-contact-split-clean", "noao"), N("07-screenspace", "07a2-ao-contact-clean", "on"), 1.0, 5.0), [(0, "r_ao 0 -> 2")])
def taa07():
    keys = [(0, 352, 482, 330, 3.5), (0.2, 375, 485, 330, 3.5), (0.5, 410, 490, 330, 3.5), (1.5, 460, 500, 330, 3.5)]
    ps = [S("07-screenspace", "07d-taa-pan-clean"), N("07-screenspace", "07d-taa-pan-clean", "taa0"), N("07-screenspace", "07d-taa-pan-clean", "taa1")]
    ls = [sc.loupe(V(p, 2.5, 1.5), keyframes=keys, duration=1.5, mode="inset", place=(1700, 760)) for p in ps]
    return sc.FlickerN(ls, [ST, OQ, on("r_taa")], 0.25, 2, 1.5)
jobs["07-screenspace/07d3-taa_loupe3-next"] = taa07
jobs["07-screenspace/07e3-ssgi_flicker3-next"] = lambda: F3([S("07-screenspace", "07e-ssgi-rack-clean"), N("07-screenspace", "07e-ssgi-rack-clean", "ssgi0"), N("07-screenspace", "07e-ssgi-rack-clean", "ssgi1")], "r_ssgi", 0.55, 3)
jobs["07-screenspace/07e-ssgi_heat-next"] = lambda: sc.pill(sc.heat(N("07-screenspace", "07e-ssgi-rack-clean", "ssgi0"), N("07-screenspace", "07e-ssgi-rack-clean", "ssgi1"), 1.0, 5.0), [(0, "r_ssgi 0 -> 1")])
# ---- 11 lava (retribution: reused seed takes; dredwerkz caustics: build-next) ----
jobs["11-lava/11b4-lava_grid3-next"] = lambda: sc.Grid([sc.clip(S("11-lava", "11b2-lava-grid-clean"), 3.5)] + [sc.clip(f"{T}/11-lava/11b2-lava-grid-clean/lava{i}.mkv", 3.5) for i in (0, 1, 3)],
    [lab("stock", "STOCK"), lab("openql", "OPENQL · r_lava 0"), lab("on", "OPENQL + r_lava 1"), lab("on", "OPENQL + r_lava 3")], 2, 6, 3.5, intro=False)
workers["11-lava/11b4-lava_grid3-next"] = 3
jobs["11-lava/11c4-heathaze_flicker3-next"] = lambda: F3s([S("11-lava", "11c-heathaze-flicker-clean"), f"{T}/11-lava/11c-heathaze-flicker-clean/off.mkv", f"{T}/11-lava/11c-heathaze-flicker-clean/on.mkv"], "r_heatHaze", 0.55, 4)
jobs["11-lava/11d3-caustics_flicker3-next"] = lambda: F3s([S("11-lava", "11d3-caustics-flicker-3s"), N("11-lava", "11d3-caustics-flicker-3s", "off"), N("11-lava", "11d3-caustics-flicker-3s", "on")], "r_caustics", 0.55, 4)
jobs["11-lava/11d3-caustics_heat-g2-next"] = lambda: sc.pill(sc.heat(N("11-lava", "11d3-caustics-flicker-3s", "off"), N("11-lava", "11d3-caustics-flicker-3s", "on"), 2.0, 2.5), [(0, "r_caustics 0 -> 1")])

# ---- r2 (director's notes): 05a new moment, 06c lingering smoke ----
H05 = [S("05-lights", "05a6-lightfx-hook"), N("05-lights", "05a6-lightfx-hook", "off"), N("05-lights", "05a6-lightfx-hook", "on")]
jobs["05-lights/05a6-lightfx_flicker3-next"] = lambda: F3(H05, "cg_lightFx", 0.75, 2, start=2.0)
W06 = [S("06-smoke", "06c3-smoke-wake"), N("06-smoke", "06c3-smoke-wake", "turb0"), N("06-smoke", "06c3-smoke-wake", "turb1")]
jobs["06-smoke/06c4-smoke_wake_flicker3-next"] = lambda: F3s(W06, "r_smokeTurbulence", 1.0, 3, stock_s=0.8, start=0.6)
jobs["06-smoke/06c4-smoke_wake_heat-next"] = lambda: sc.pill(sc.heat(V(W06[1], 1.5, 5.0), V(W06[2], 1.5, 5.0), 1.0, 5.0), [(0, "r_smokeTurbulence 0 -> 1")])

if __name__ == "__main__":
    sel = sys.argv[1:] or list(jobs)
    for name in sel:
        os.makedirs(os.path.dirname(f"{OUT}/{name}"), exist_ok=True); os.makedirs(os.path.dirname(f"{PX}/{name}"), exist_ok=True)
        c = jobs[name]()
        if os.environ.get("SNAP"):
            os.makedirs(SNAPS, exist_ok=True)
            for t in [float(x) for x in os.environ["SNAP"].split(",")]:
                sc.snap(c, min(t, c.duration - 0.02), f"{SNAPS}/{os.path.basename(name)}_{t}.jpg")
            continue
        print("==", name, round(c.duration, 2), flush=True)
        sc.render(c, f"{OUT}/{name}.mov", f"{PX}/{name}.mp4", workers=workers.get(name, 4))
