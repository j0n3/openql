#!/usr/bin/python3 -I
"""cost_fx.py - GPU cost of an effect at 2560x1440 on Titan: A/B launches on the same frozen demo frame,
same camera, full look, uncapped (com_maxfps 0, r_swapInterval 0, r_finish 1 so the frame interval includes
the GPU). Each sample: r_frameStats N (median frame interval) plus the effect's own profiler when it has one.
Alternates the variants, REPS times. Writes review/checks/cost-<name>.json.

usage: cost_fx.py ch12|ch13
"""
import json, os, re, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shoot  # noqa: E402

OK = "steam/CA-j0n3-okremix-2025_05_16-19_27_28.dm_91"
DI = "steam/DOM-j0n3-deepinside-2025_10_10-23_14_06.dm_91"
WFX = {"cg_gauntletFx": "1", "cg_bulletFx": "1", "cg_shotgunFx": "1", "cg_nailFx": "1", "cg_grenadeFx": "1",
       "cg_bfgFx": "1", "cg_weaponFxDetail": "2"}
SETS = {
    "ch12": [  # the blood pool on the polished floor (12b camera)
        ("pool-ssr", OK, 284.2, ["dc move 0 99999 -343,2316,784 -343,2316,784 75 linear 4,-90,0"],
         {"off": {"r_ssr": "0"}, "on": {}}, "r_ssrProfile"),
        ("pool-gore", OK, 284.2, ["dc move 0 99999 -343,2316,784 -343,2316,784 75 linear 4,-90,0"],
         {"off": {"cg_goreQuality": "0"}, "on": {}}, None),
    ],
    "ch13": [  # the lightning catalogue camera, beam on screen
        ("lg-style", DI, 69.5, ["dc move 0 99999 1300,790,380 1300,790,380 82 linear 9,180,0"],
         {"1": dict(WFX, cg_lightningStyle="1"), "17": dict(WFX, cg_lightningStyle="17"),
          "20": dict(WFX, cg_lightningStyle="20")}, "r_beamFxProfile"),
        ("shockwave", DI, 79.85, ["dc move 0 99999 1080,880,340 1080,880,340 80 linear 13,-135.5,0"],
         {"off": dict(WFX, r_shockwave="0"), "on": dict(WFX)}, "r_shockwaveProfile"),
    ],
}
N = 400
REPS = 3


def measure(name, demo, t, cam, extra, prof):
    lat, live = shoot.load_look(shoot.DEFAULT_LOOK)
    cv = dict(lat)
    cv.update(live)
    cv.update(extra)
    cv.update({"com_maxfps": "0", "r_swapInterval": "0", "r_finish": "1"})
    g = shoot.Game("cost-%s" % name)
    try:
        g.start(cv)
        g.send("com_maxfps 0")
        live2 = dict(live)
        live2.update(extra)
        g.load_demo(shoot.resolve_demo(demo), live2)
        g.send("dc clear\n" + "\n".join(cam))
        g.seek(t)
        g.send("wait 120")
        time.sleep(3)
        mark = len(g.text())
        g.send("r_frameStats %d" % N + ("; %s %d" % (prof, N) if prof else ""))
        end = time.time() + 120
        out = ""
        while time.time() < end:
            out = g.text()[mark:]
            if "framestats:" in out and (not prof or out.count("\n") >= 3):
                time.sleep(4)
                out = g.text()[mark:]
                break
            time.sleep(1)
        g.send("r_frameStats 0")
        fs = re.search(r"framestats: (\d+) frames avg ([\d.]+) ms median ([\d.]+) ms p99 ([\d.]+)", out)
        plines = [l for l in out.splitlines() if prof and prof.replace("r_", "").replace("Profile", "").lower() in l.lower()
                  and "ms" in l]
        return {"median_ms": float(fs.group(3)) if fs else None, "avg_ms": float(fs.group(2)) if fs else None,
                "p99_ms": float(fs.group(4)) if fs else None, "profiler": plines[:3]}
    finally:
        g.stop()


def main():
    which = sys.argv[1]
    res = []
    with shoot.GpuLock(wait=7200):
        for name, demo, t, cam, variants, prof in SETS[which]:
            for rep in range(REPS):
                for vn, extra in variants.items():
                    r = measure("%s-%s" % (name, vn), demo, t, cam, extra, prof)
                    r.update(scene=name, variant=vn, rep=rep)
                    shoot.log(json.dumps(r)[:300])
                    res.append(r)
    summary = {}
    for r in res:
        if r["median_ms"] is not None:
            summary.setdefault(r["scene"], {}).setdefault(r["variant"], []).append(r["median_ms"])
    summ = {s: {v: round(sorted(x)[len(x) // 2], 3) for v, x in vs.items()} for s, vs in summary.items()}
    gpu = os.popen("nvidia-smi --query-gpu=name --format=csv,noheader").read().strip()
    out = os.path.join(shoot.ROOT, "review/checks/cost-%s.json" % which)
    json.dump({"gpu": gpu, "size": "2560x1440", "look": shoot.DEFAULT_LOOK, "frames_per_sample": N,
               "median_of_medians_ms": summ, "results": res}, open(out, "w"), indent=1)
    print(json.dumps(summ, indent=1))


if __name__ == "__main__":
    main()
