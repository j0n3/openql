#!/usr/bin/python3 -I
"""Edge-chip cost at 2560x1440 on Titan: r_edgeChip 0 vs 1 (latched: a launch each), same demo, same frozen frame,
same camera, full look (showcase-v1), uncapped frame rate; r_edgeChipProfile N prints GPU time, back end CPU time
and frame interval (best / median / worst) of the next N frames. Alternates off/on, reps times per scene.
Writes review/checks/edgechip-cost.json."""
import json, os, re, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shoot  # noqa: E402

SCENES = [
    ("okremix-block", "steam/CA-j0n3-okremix-2025_12_18-20_26_32.dm_91", 300.0,
     ["dc move 0 99999 -2375,3437,616 -2375,3437,616 70 linear", "dc look 0 99999 -2389,3323,601"]),
    ("okremix-wide", "steam/CA-j0n3-okremix-2025_12_18-20_26_32.dm_91", 300.0,
     ["dc move 0 99999 -2560,3975,640 -2560,3975,640 90 linear 12,346,0"]),
    ("ts_ca1-arch", "steam/CA-j0n3-ts_ca1-2026_01_01-19_36_56.dm_91", 61.0,
     ["dc move 0 99999 273,414,300 273,414,300 90 linear -18,34,0"]),
]
N = 500
REPS = 3


def measure(scene, chip):
    name, demo, t, cam = scene
    lat, live = shoot.load_look(shoot.DEFAULT_LOOK)
    cv = dict(lat)
    cv.update(live)
    cv["r_edgeChip"] = str(chip)
    cv["com_maxfps"] = "0"
    g = shoot.Game("cost-%s-%d" % (name, chip))
    try:
        g.start(cv)
        g.send("com_maxfps 0")
        g.load_demo(shoot.resolve_demo(demo), live)
        g.send("dc clear\n" + "\n".join(cam))
        g.seek(t)
        g.send("wait 120")
        time.sleep(3)
        mark = len(g.text())
        g.send("r_edgeChipProfile %d" % N)
        end = time.time() + 120
        out = ""
        while time.time() < end:
            out = g.text()[mark:]
            if re.search(r"gpu", out, re.I) and out.count("\n") >= 2 and g.cvar("r_edgeChipProfile")[0] == "0":
                break
            time.sleep(1)
        lines = [l for l in out.splitlines() if "edgechip" in l.lower() or "gpu" in l.lower() or "interval" in l.lower()]
        status = g.send("r_effectsStatus")
        return {"scene": name, "r_edgeChip": chip, "lines": lines,
                "edgechip_status": [l for l in status.splitlines() if "edgechips" in l]}
    finally:
        g.stop()


def main():
    res = []
    with shoot.GpuLock():
        for scene in SCENES:
            for rep in range(REPS):
                for chip in (0, 1):
                    r = measure(scene, chip)
                    r["rep"] = rep
                    shoot.log(json.dumps(r)[:400])
                    res.append(r)
    gpu = os.popen("nvidia-smi --query-gpu=name,driver_version --format=csv,noheader").read().strip()
    json.dump({"gpu": gpu, "size": "2560x1440", "look": shoot.DEFAULT_LOOK, "frames_per_sample": N, "results": res},
              open(os.path.join(shoot.ROOT, "review/checks/edgechip-cost.json"), "w"), indent=1)


if __name__ == "__main__":
    main()
