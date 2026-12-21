"""Candidate take specs for the 05a / 06c re-shoot (director's notes, second unit).
05a: over-the-shoulder follow on the shooter, aimed 55 % of the way to the target, 0.25x, off/on.
06c: fixed camera 320 units from the cloud centre, 0.5x, turb0/turb1/turb1b (launch-to-launch floor)."""
import json, math
SH = "/home/j0n3/showcase"
rs = [json.loads(l) for l in open(f"{SH}/review/checks/stock/scout-2u-r2.json.part.jsonl")]
def rec(kind, demo, t):
    key = "fire" if kind == "05a" else "T"
    return next(r for r in rs if r["kind"] == kind and r["demo"] == demo + ".dm_91" and abs(r[key] - t) < 0.01)
B = {"cg_impactDebris": "0", "cg_impactSparks": "0", "cg_ambientParticles": "0", "cg_brassTime": "0", "com_seed": "1"}
C05 = {"a": ("CA-hiddenfortress-2025_06_12-01_25_57", 457.050, 1), "b": ("CA-j0n3-hiddenfortress-2025_05_10-02_47_42", 373.700, -1),
       "c": ("CA-j0n3-hiddenfortress-2025_07_09-01_14_23", 696.850, 1)}
C06 = {"a": ("CA-j0n3-hiddenfortress-2026_04_10-01_36_44", 582.900, 180), "b": ("CA-j0n3-hiddenfortress-2026_12_01-01_03_47", 394.700, 180),
       "c": ("CA-j0n3-hiddenfortress-2025_09_21-15_55_54", 172.100, 180)}
paths = []
for k, (demo, t, side) in C05.items():
    r = rec("05a", demo, t); F, I = r["from"], r["to"]
    ux, uy = I[0] - F[0], I[1] - F[1]; L = math.hypot(ux, uy) or 1; n = (-uy / L, ux / L)
    off = (-ux / L * 150 + side * n[0] * 70, -uy / L * 150 + side * n[1] * 70, 45)
    t0, t1 = round(r["fire"] - 0.6, 3), round(r["impact"] + 0.8, 3)
    spec = {"id": f"05a6-cand-{k}", "map": r["map"], "demo": f"steam/{demo}.dm_91", "start": t0, "end": t1, "timescale": 0.25,
            "camera": [f"dc follow {t0} {t1} {r['shooter']} {off[0]:.0f},{off[1]:.0f},{off[2]:.0f} 85",
                       f"dc look {t0} {t1} {r['shooter']}~{r['target']}~0.55"],
            "base_cvars": dict(B), "variants": {"off": {"cg_lightFx": "0"}, "on": {"cg_lightFx": "1"}},
            "latched": True, "quality": "lossless", "look": "showcase-v3",
            "notes": f"05a re-shoot candidate (director's note: shooter, target and rocket in every snapshot). Index: fire {r['fire']} -> hit {r['impact']}, "
                     f"missile e{r['missile']} logged once, shooter {r['shooter']} and target {r['target']} present from fire-1.5 to hit+1.0."}
    p = f"{SH}/shots/05-lights/05a6-cand-{k}.json"; json.dump(spec, open(p, "w"), indent=1); paths.append(p)
for k, (demo, t, ang) in C06.items():
    r = rec("06c", demo, t); C = r["centre"]; a = math.radians(ang + 45)
    P = [C[0] + 320 * math.cos(a), C[1] + 320 * math.sin(a), C[2] + 60]
    t0, t1 = round(t - 0.5, 3), round(t + 2.5, 3)
    spec = {"id": f"06c2-cand-{k}", "map": r["map"], "demo": f"steam/{demo}.dm_91", "start": t0, "end": t1, "timescale": 0.5,
            "camera": [f"dc fixed {t0} {t1} {P[0]:.0f} {P[1]:.0f} {P[2]:.0f} 80", f"dc look {t0} {t1} {C[0]},{C[1]},{C[2]}"],
            "base_cvars": {"com_seed": "1"}, "variants": {"turb0": {"r_smokeTurbulence": "0"}, "turb1": {"r_smokeTurbulence": "1"}},
            "latched": True, "quality": "lossless", "look": "showcase-v3",
            "notes": f"06c re-shoot candidate (director's note: lingering smoke with traffic). Index: {r['trails']} trails through a 220-unit ball "
                     f"at {C} in the 3 s before {t}; walkers {len(r['walkers'])}, missiles after {r['missiles_after']}, rails after {r['rails_after']}."}
    p = f"{SH}/shots/06-smoke/06c2-cand-{k}.json"; json.dump(spec, open(p, "w"), indent=1); paths.append(p)
print("\n".join(paths))
