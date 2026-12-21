#!/usr/bin/env python3
"""seek_time.py [reps] - chapter 02a numbers: how long a demo seek to 9:12 takes with cl_demoFastSeek 0 (the old
walk, one drawn frame per demo second) and 1 (read without drawing), on the film build at 2560x1440 with the
showcase look, com_maxfpsUnfocused 0 (the walk is not held at the unfocused 60 fps cap).

For each rep and mode: seek to 0:05, set the mode, seek to 9:12; record cl_demoSeekMsec (the engine's own
figure) and the wall time from the seekdemo line until cl_demoPos reads the target (polled every 50 ms).
Writes review/checks/seek-02a.json.
"""
import json
import os
import statistics
import sys
import time

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import shoot  # noqa: E402

DEMO = "steam/CA-j0n3-okremix-2025_05_16-19_27_28.dm_91"
FROM, TO = 5.0, 552.0


def main():
    reps = int(sys.argv[1]) if len(sys.argv) > 1 else 3
    look_latched, look_live = shoot.load_look("showcase-v3")
    cv = dict(look_latched)
    cv.update(look_live)
    cv["com_maxfpsUnfocused"] = "0"
    game = shoot.Game("seektime", (2560, 1440))
    res = []
    with shoot.GpuLock():
        try:
            game.start(cv)
            game.load_demo(shoot.resolve_demo(DEMO), cv)
            game.send("set com_maxfpsUnfocused 0")
            for r in range(reps):
                for mode in (0, 1):
                    game.send("set cl_demoFastSeek 1")
                    game.seek(FROM)
                    game.send("set cl_demoFastSeek %d" % mode)
                    t0 = time.time()
                    game.seek(TO)
                    wall = time.time() - t0
                    ms, _ = game.cvar("cl_demoSeekMsec")
                    res.append({"rep": r, "cl_demoFastSeek": mode, "cl_demoSeekMsec": float(ms) if ms else None,
                                "wall_s_incl_poll": round(wall, 3)})
                    print(res[-1], flush=True)
        finally:
            game.stop()
    summ = {}
    for mode in (0, 1):
        ms = [x["cl_demoSeekMsec"] for x in res if x["cl_demoFastSeek"] == mode and x["cl_demoSeekMsec"] is not None]
        wl = [x["wall_s_incl_poll"] for x in res if x["cl_demoFastSeek"] == mode]
        summ[str(mode)] = {"median_seek_ms": statistics.median(ms) if ms else None, "median_wall_s": statistics.median(wl)}
    out = {"demo": DEMO.split("/")[-1].split("-")[2], "from_s": FROM, "to_s": TO, "size": "2560x1440",
           "look": "showcase-v3", "com_maxfpsUnfocused": 0, "results": res, "summary": summ,
           "note": "wall time includes shoot.py's 50 ms polling and a 20-frame wait after landing"}
    p = os.path.join(os.path.dirname(HERE), "review", "checks", "seek-02a.json")
    json.dump(out, open(p, "w"), indent=1)
    print(json.dumps(summ))


if __name__ == "__main__":
    main()
