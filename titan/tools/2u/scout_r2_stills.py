"""Stills for the 05a / 06c re-scout candidates: computed side cameras, two sides each (one game launch per candidate)."""
import json, math, os, subprocess, sys
SH = "/home/j0n3/showcase"
C05 = [("CA-hiddenfortress-2025_06_12-01_25_57", 457.050), ("CA-hiddenfortress-2025_09_22-23_01_28", 267.175),
       ("CA-hiddenfortress-2026_01_03-02_19_51", 174.150), ("CA-j0n3-hiddenfortress-2025_05_10-02_47_42", 373.700),
       ("CA-hiddenfortress-2026_02_10-23_42_39", 275.900), ("CA-j0n3-hiddenfortress-2025_07_09-01_14_23", 696.850)]
C06 = [("CA-j0n3-hiddenfortress-2026_04_10-01_36_44", 582.900), ("CA-j0n3-hiddenfortress-2026_12_01-01_03_47", 394.700),
       ("CA-j0n3-hiddenfortress-2025_09_21-15_55_54", 172.100), ("CA-j0n3-hiddenfortress-2026_01_02-01_22_31", 409.325),
       ("CA-hiddenfortress-2025_07_28-23_26_50", 438.325), ("CA-j0n3-hiddenfortress-2025_12_03-00_36_50", 482.650)]
rs = [json.loads(l) for l in open(f"{SH}/review/checks/stock/scout-2u-r2.json.part.jsonl")]
def find(kind, demo, t):
    key = "fire" if kind == "05a" else "T"
    return next(r for r in rs if r["kind"] == kind and r["demo"] == demo + ".dm_91" and abs(r[key] - t) < 0.01)
base = json.load(open(f"{SH}/shots/05-lights/05a5-chase-lightfx-3s.json"))
env = dict(os.environ, SHOWCASE_BUILD=f"{SH}/build-next", SHOWCASE_GAME_DIR=f"{SH}/build-next/build/next/game",
           SHOWCASE_HOME=f"{SH}/home-seed-clean", SHOWCASE_TAKES=f"{SH}/overflow-2u/takes")
def fmt(p): return ",".join(f"{x:.0f}" for x in p)
jobs = []
for k, (demo, t) in enumerate(C05):
    r = find("05a", demo, t); F, I = r["from"], r["to"]
    M = [(F[i] + I[i]) / 2 for i in range(3)]; ux, uy = I[0] - F[0], I[1] - F[1]; L = math.hypot(ux, uy) or 1
    n = (-uy / L, ux / L); D = max(320, 0.85 * r["dist"])
    t0, t1 = r["fire"] - 0.6, r["impact"] + 0.8
    cams = []
    if os.environ.get("OTS"):
        for s in (1, -1):   # over the shoulder: behind the shooter along the shot, a little to one side and up
            off = (-ux / L * 150 + s * n[0] * 70, -uy / L * 150 + s * n[1] * 70, 45)
            cams.append(f"dc follow {t0:.3f} {t1:.3f} {r['shooter']} {off[0]:.0f},{off[1]:.0f},{off[2]:.0f} 85; dc look {t0:.3f} {t1:.3f} {r['shooter']}~{r['target']}~0.55")
    else:
      for s in (1, -1):
        P = [M[0] + s * n[0] * D, M[1] + s * n[1] * D, M[2] + 40]
        cams.append(f"dc fixed {t0:.3f} {t1:.3f} {P[0]:.0f} {P[1]:.0f} {P[2]:.0f} 80; dc look {t0:.3f} {t1:.3f} {r['shooter']}~{r['target']}")
    jobs.append(("05-lights", f"scout-05a-r2-{k}" + ("-ots" if os.environ.get("OTS") else ""), demo, r["map"], t0, t1, cams, [round(r["fire"] - 0.3, 3), round(r["fire"] + 0.2, 3), round(r["impact"] + 0.05, 3)]))
for k, (demo, t) in enumerate(C06):
    r = find("06c", demo, t); C = r["centre"]
    cams = []
    for ang in (0, 180):
        a = math.radians(ang + 45)
        P = [C[0] + 320 * math.cos(a), C[1] + 320 * math.sin(a), C[2] + 60]
        cams.append(f"dc fixed {t - 1:.3f} {t + 3:.3f} {P[0]:.0f} {P[1]:.0f} {P[2]:.0f} 80; dc look {t - 1:.3f} {t + 3:.3f} {fmt(C)}")
    jobs.append(("06-smoke", f"scout-06c-r2-{k}", demo, r["map"], t - 1, t + 3, cams, [round(t - 0.2, 3), round(t + 1.0, 3), round(t + 2.0, 3)]))
sel = sys.argv[1:]
for ch, sid, demo, mp, t0, t1, cams, times in jobs:
    if sel and sid not in sel:
        continue
    spec = {"id": sid, "map": mp, "demo": f"steam/{demo}.dm_91", "start": round(t0, 3), "end": round(t1, 3), "timescale": 1.0,
            "base_cvars": dict(base["base_cvars"]), "variants": {"on": {}}, "latched": True, "quality": "lossless",
            "look": "showcase-v3", "camera": cams[0].split("; "), "notes": "second unit re-scout (director's note), candidate still"}
    p = f"{SH}/shots/{ch}/{sid}.json"; json.dump(spec, open(p, "w"), indent=1)
    args = ["/usr/bin/python3", "-I", f"{SH}/tools/shoot.py", "still", p, "on"] + [str(x) for x in times]
    for c in cams:
        args += ["--cam", c]
    print("==", sid, demo, flush=True)
    subprocess.run(args, env=env, cwd=SH)
