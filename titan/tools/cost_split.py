#!/usr/bin/env python3
"""cost_split.py [reps] - the 14 footer number: frame time of `broadcast split 0` against the single view.

Same bench as cost_fx.py (film build, 2560x1440, showcase look, com_maxfps 0, r_swapInterval 0, r_finish 1,
r_frameStats over 400 frames), on the 14a scene (okremix CA 550.5, open exposure range as in the shot).
Differences from cost_fx's ch14 set, whose split samples were unreliable (the split did not always apply):
- one launch, single and split alternated in it (no launch-to-launch variance between the pair);
- every split sample is taken only after `broadcast status` reports layout=split, and is checked again after;
- every sample starts from seekdemo 550.5 (frozen); only if the split has not applied there does the demo run a
  moment before freezing again (logged in the results via layout_before).
SPLIT_MODE=pip measures the picture-in-picture layout instead. Writes review/checks/cost-ch14-<mode>.json.
"""
import json
import os
import re
import statistics
import sys
import time

MODE = os.environ.get("SPLIT_MODE", "split")   # split | pip

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shoot  # noqa: E402

DEMO = "steam/CA-j0n3-okremix-2025_05_16-19_27_28.dm_91"
T0 = 550.5
N = 400
FORCE = {"r_forceAutoExposure": "1", "r_forceAutoExposureMin": "-2", "r_forceAutoExposureMax": "5"}


def framestats(g):
    mark = len(g.text())
    g.send("r_frameStats %d" % N)
    end = time.time() + 120
    while time.time() < end:
        out = g.text()[mark:]
        m = re.search(r"framestats: (\d+) frames avg ([\d.]+) ms median ([\d.]+) ms p99 ([\d.]+)", out)
        if m:
            g.send("r_frameStats 0")
            return {"median_ms": float(m.group(3)), "avg_ms": float(m.group(2)), "p99_ms": float(m.group(4))}
        time.sleep(0.5)
    raise RuntimeError("no framestats")


def layout(g):
    out = g.send("broadcast status")
    m = re.search(r"layout=(\w+)", out)
    return m.group(1) if m else "?", out.strip().splitlines()[-1] if out.strip() else ""


def settle(g, cmd):
    g.seek(T0)
    g.send(cmd)
    g.send("wait 60")
    time.sleep(1.5)
    if cmd.startswith("broadcast " + MODE) and layout(g)[0] != MODE:
        # a frozen demo may not advance the transition: let it run a moment, then go back to the same snapshot
        g.send("cl_freezeDemo 0")
        g.send("wait 20")
        time.sleep(0.5)
        g.send("cl_freezeDemo 1")
        g.send("wait 30")
        time.sleep(1.0)


def main():
    reps = int(sys.argv[1]) if len(sys.argv) > 1 else 5
    lat, live = shoot.load_look(shoot.DEFAULT_LOOK)
    cv = dict(lat)
    cv.update(live)
    cv.update(FORCE)
    cv.update({"com_maxfps": "0", "r_swapInterval": "0", "r_finish": "1"})
    live2 = dict(live)
    live2.update(FORCE)
    res = []
    g = shoot.Game("cost-split")
    with shoot.GpuLock(wait=7200):
        try:
            g.start(cv)
            g.send("com_maxfps 0")
            g.load_demo(shoot.resolve_demo(DEMO), live2)
            g.send("dc clear")
            g.seek(T0)
            for r in range(reps):
                for variant, cmd in (("single", "broadcast off"), (MODE, "broadcast %s 0" % MODE)):
                    settle(g, cmd)
                    lay0, st0 = layout(g)
                    if variant == MODE and lay0 != MODE:
                        res.append({"rep": r, "variant": variant, "skipped": "layout=%s" % lay0, "status": st0})
                        print(res[-1], flush=True)
                        continue
                    fs = framestats(g)
                    lay1, st1 = layout(g)
                    fs.update(rep=r, variant=variant, layout_before=lay0, layout_after=lay1)
                    res.append(fs)
                    print(fs, flush=True)
        finally:
            g.stop()
    ok = [x for x in res if "median_ms" in x and (x["variant"] == "single" or x["layout_after"] == MODE)]
    pairs = []
    for r in range(reps):
        a = [x for x in ok if x["rep"] == r and x["variant"] == "single"]
        b = [x for x in ok if x["rep"] == r and x["variant"] == MODE]
        if a and b:
            pairs.append(round(b[0]["median_ms"] - a[0]["median_ms"], 3))
    summ = {"single_median_ms": statistics.median([x["median_ms"] for x in ok if x["variant"] == "single"]),
            MODE + "_median_ms": statistics.median([x["median_ms"] for x in ok if x["variant"] == MODE] or [float("nan")]),
            "pair_diffs_ms": pairs, "median_pair_diff_ms": statistics.median(pairs) if pairs else None}
    gpu = os.popen("nvidia-smi --query-gpu=name --format=csv,noheader").read().strip()
    out = os.path.join(shoot.ROOT, "review/checks/cost-ch14-%s.json" % MODE)
    json.dump({"gpu": gpu, "size": "2560x1440", "look": shoot.DEFAULT_LOOK, "frames_per_sample": N, "scene": "okremix 550.5",
               "summary": summ, "results": res}, open(out, "w"), indent=1)
    print(json.dumps(summ))


if __name__ == "__main__":
    main()
