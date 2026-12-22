"""Cold open v4 (second unit, director's brief): comps for the two cuts made from the same takes.
- standalone showcase: entry on Lowest settings, then one segment per step (Lowest -> STOCK -> OPENQL -> each visible
  layer): label (name . what it adds), three off/on alternations at 3 s per state, then 3 s of difference map;
- film (~45 s): entry, one orbit with the layers cut in place, a full-frame heat, the unfreeze.
Takes: 00f-entry-lowest (next3), 00f-orbit-lowest, 00b-orbit-ends-v2-stock3, 00b3-orbit-layers-3s (base, L2..L9),
00f-unfreeze.  Visible layers from review/checks/stock/cold-v4-steps.json (L6 weapons, L8 edges and lava are not).
usage: python3 cold_comp.py [job ...]     SNAP=t,t python3 cold_comp.py job"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import comp_v5 as cv          # memory caps (decoder/encoder threads) and helpers
sc, V = cv.sc, cv.V
sc.STATE_STYLE["lowest"] = dict(bg=(18, 18, 20, 235), fg=(172, 174, 180), dot=(172, 174, 180), fill_dot=False)

O2 = "/home/j0n3/showcase/overflow-2u/takes/00-cold"
O1 = "/home/j0n3/showcase/overflow/takes/00-cold"
E_LO = f"{O2}/00f-entry-lowest/lowest-next3.mkv"
O_LO = f"{O2}/00f-orbit-lowest/lowest-next.mkv"
O_ST = f"{O1}/00b-orbit-ends-v2-stock3/stock.mkv"
P = {v: f"{O1}/00b3-orbit-layers-3s/{v}.mkv" for v in ("base", "L2-lights", "L3-smoke", "L4-ao", "L5-blood", "L6-weapons", "L7-flare", "L8-edges", "L9-grade")}
UNF = f"{O2}/00f-unfreeze/L9-grade-next.mkv"
OUT, PX = "/home/j0n3/showcase/overflow-2u/comp/00-cold", "/mnt/500ssd/showcase/review-2u/comp/00-cold"
LOW, STK, OQ = ("lowest", "LOWEST SETTINGS"), ("stock", "STOCK"), ("openql", "OPENQL")
def on(t): return ("on", "OPENQL + " + t)
SETTINGS = "r_picmip 10 · r_vertexLight 1 · r_dynamicLight 0 · cg_shadows 0 · r_lodBias 2 · bilinear"

def segment(off, onp, s_off, s_on, label, gain, flick_start=0.0, heat_start=17.0):
    flick = sc.FlickerN([V(off, flick_start, 18.0), V(onp, flick_start, 18.0)], [s_off, s_on], 3.0, 3, 18.0)
    heat = sc.heat(V(off, heat_start, 3.0), V(onp, heat_start, 3.0), gain, 3.0)
    return sc.pill(sc.cut([flick, heat]), [(0.0, label), (18.0, f"difference map ×{gain:g} · {label.split(' · ')[0]}")])

J = {}
J["sa-01-entry"] = lambda: sc.pill(sc.states(V(E_LO, 0.5, 7.0), [(0, LOW)]), [(0.3, SETTINGS)])
J["sa-02-lowest-stock"] = lambda: segment(O_LO, O_ST, LOW, STK, "STOCK · the engine as shipped, every OpenQL effect off", 1, 0.0, 2.0)
J["sa-03-stock-openql"] = lambda: segment(O_ST, P["base"], STK, OQ, "OPENQL · HDR, tone mapping, 8× MSAA, sun and player shadows, normal and cube maps, soft sprites, haze", 1, 0.0, 3.0)
J["sa-04-lights"] = lambda: segment(P["base"], P["L2-lights"], OQ, on("#5 light and shadows"), "#5 Light and shadows · explosions and shots light the scene and cast shadows", 1, 0.0, 8.0)
J["sa-05-smoke"] = lambda: segment(P["L2-lights"], P["L3-smoke"], OQ, on("#6 smoke"), "#6 Smoke · lit, volumetric smoke that hangs in the air", 2, 0.0, 10.0)
J["sa-06-ao"] = lambda: segment(P["L3-smoke"], P["L4-ao"], OQ, on("#7 AO, bounce light"), "#7 AO, bounce light · corners darken, walls bounce their colour, edges stop crawling", 4, 0.0, 11.0)
J["sa-07-blood"] = lambda: segment(P["L4-ao"], P["L5-blood"], OQ, on("#12 blood, wet floor"), "#12 Blood, wet floor · blood stays where it lands, the floor reflects", 4, 2.0, 13.0)
J["sa-08-flare"] = lambda: segment(P["L6-weapons"], P["L7-flare"], OQ, on("#8 flare, dirt"), "#8 Flare, dirt · lens flares and lens dirt, sun shafts, soft beams", 6, 0.0, 15.0)
J["sa-09-grade"] = lambda: segment(P["L8-edges"], P["L9-grade"], OQ, on("#4 grade"), "#4 Grade · a film colour table (LUT) on the whole frame", 6, 0.0, 17.0)
UNF13 = f"{O2}/00f-unfreeze/no13-next.mkv"
def unfreeze13():
    # the blast is 3.4 s long: one pass off, one pass on, then the difference map (3 s per state is not possible twice)
    a = sc.states(V(UNF13, 0.0, 3.43), [(0, OQ)])
    b = sc.states(V(UNF, 0.0, 3.43), [(0, on("#13 rocket, shockwave"))])
    h = sc.heat(V(UNF13, 0.2, 3.0), V(UNF, 0.2, 3.0), 2, 3.0)
    lab = "#13 Rocket, shockwave · the blast bends the air and throws debris"
    tail = sc.states(V(UNF, 1.9, 1.5), [(0, on("full look"))])
    c = sc.cut([a, b, h, tail])
    return sc.pill(c, [(0.0, lab), (6.86, "difference map ×2 · #13 Rocket, shockwave"), (9.86, "Not visible in this shot: #9 edge chips · no lava in frame")])
J["sa-10-unfreeze"] = unfreeze13
# film
J["film-01-entry"] = lambda: sc.states(V(E_LO, 0.5, 7.0), [(0, LOW)])
def film_orbit():
    seq = [(O_LO, 0, 1), (O_ST, 1, 2), (P["base"], 3, 2), (P["L2-lights"], 5, 2.5), (P["L3-smoke"], 7.5, 2), (P["L4-ao"], 9.5, 2),
           (P["L5-blood"], 11.5, 2.5), (P["L7-flare"], 14, 2.5), (P["L9-grade"], 16.5, 3.5)]
    c = sc.cut([s[0] for s in seq], [s[1] for s in seq], [s[2] for s in seq])
    return sc.states(c, [(0, LOW), (1, STK), (3, OQ)])
J["film-02-orbit"] = film_orbit
J["film-03-heat"] = lambda: sc.pill(sc.heat(V(O_ST, 18.5, 1.5), V(P["L9-grade"], 18.5, 1.5), 1, 1.5), [(0.0, "every pixel that changed")])
WORKERS = {"sa-01-entry": 4}

if __name__ == "__main__":
    sel = sys.argv[1:] or list(J)
    os.makedirs(OUT, exist_ok=True); os.makedirs(PX, exist_ok=True)
    for name in sel:
        c = J[name]()
        if os.environ.get("SNAP"):
            os.makedirs(cv.SNAPS, exist_ok=True)
            for t in [float(x) for x in os.environ["SNAP"].split(",")]:
                sc.snap(c, min(t, c.duration - 0.02), f"{cv.SNAPS}/cold_{name}_{t}.jpg")
            continue
        print("==", name, round(c.duration, 2), flush=True)
        # full-size H.264 CRF 12 intermediates (ProRes 422 HQ ran /home out of space: ~2 GB per 21 s segment)
        sc.render(c, f"{OUT}/{name}.mp4", None, prores=False, proxy_size=None, h264_crf=12, workers=3)
