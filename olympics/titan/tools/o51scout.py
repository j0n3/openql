#!/usr/bin/python3 -I
"""o51scout.py - where the followed bot is in an O-51 demo, for placing cameras.

  o51scout.py <demo-name> [step_s=0.5] [t0] [t1]

Parses home-o51/baseq3/demos/<demo>.dm_91 with demoparse (pov = the followed bot), prints
t / origin / horizontal speed / vz every step, and the sidecar's phase and result lines.
"""
import json, math, os, subprocess, sys

HOME = os.environ.get("SHOWCASE_HOME", "/home/j0n3/showcase/olympics/home-o51")
DP = "/mnt/4TB/ioquakelive-videos/tools/demoparse/build/demoparse"


def snaps(demo):
    p = os.path.join(HOME, "baseq3", "demos", demo + ".dm_91")
    out = subprocess.run([DP, "-o", "-", p], capture_output=True, text=True).stdout
    return [d for d in map(json.loads, out.splitlines()) if d.get("e") == "snap"]


def main():
    demo = sys.argv[1]
    step = float(sys.argv[2]) if len(sys.argv) > 2 else 0.5
    t0 = float(sys.argv[3]) if len(sys.argv) > 3 else 0
    t1 = float(sys.argv[4]) if len(sys.argv) > 4 else 1e9
    side = json.load(open(os.path.join(HOME, "baseq3", "demos", demo + ".json")))
    print("phases:", side["demo_time_of"], "ended by", side["competition_ended_by"])
    for x in side["lines"]:
        l = x["line"]
        if any(k in l for k in ("ghost saved", "results", "Olympics: 1 ", "Olympics: 2 ", " 1. ", "Olympics: out",
                                "Olympics: mark", "Olympics: foul", "announce")):
            print("  %7.2f  %s" % (x["t"], l[:150]))
    nxt = t0
    for s in snaps(demo):
        t = s["t"] / 1000.0
        if t < nxt or t > t1:
            continue
        nxt = t + step
        o, v = s["o"], s["v"]
        print("%6.2f  o %6d %6d %5d  hs %4d  vz %5d  w %d  gnd %d" % (
            t, o[0], o[1], o[2], math.hypot(v[0], v[1]), v[2], s.get("w", 0), s.get("gnd", 0)))


if __name__ == "__main__":
    main()
