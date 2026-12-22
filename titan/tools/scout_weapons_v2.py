#!/usr/bin/env python3
"""scout_weapons_v2.py - ch13 rebuild scouting (v2: the recording client from the gamestate, and the view at the event must be its own;
v1 took the last snap's view, which in CA is often a followed teammate, so some kills were another player's): per weapon, demo moments where the demo player (POV) fires it,
from the raw demo index (index_raw/*.jsonl), over the j0n3 Steam demos the capture home can play.

Per demo, for the POV client:
  rail (w7)      kills with the railgun (mod 10): time, shot length, on ground, speed
  gauntlet (w1)  kills with the gauntlet (mod 2)
  shotgun (w3)   kills with the shotgun (mod 1); grenade (w4) kills (mod 4/5)
  lg (w6)        continuous fire runs (gaps <= 120 ms): length, hits during the run
  plasma (w8)    continuous fire runs
  bfg/nail/prox/chaingun (w9/11/12/13): any fire run
Writes review/checks/ch13-scout.json (top candidates per weapon). Player names are not read or written.
"""
import glob
import json
import math
import os
import sys
from multiprocessing import Pool

IDX = "/mnt/4TB/ioquakelive-videos/index_raw"
STEAM = "/home/j0n3/showcase/home-clean/baseq3/demos/steam"
W = {1: "gauntlet", 3: "shotgun", 4: "grenade", 6: "lg", 7: "rail", 8: "plasma", 9: "bfg", 11: "nail", 12: "prox", 13: "chaingun"}
KILLMOD = {10: "rail", 2: "gauntlet", 1: "shotgun", 3: "mg", 4: "grenade", 5: "grenade"}


def scan(name):
    path = os.path.join(IDX, name[:-6] + ".jsonl")
    if not os.path.exists(path):
        return []
    pov = None   # the recording client (gamestate clientnum), not the last snap's view
    snaps, fires, kills, hits, rails = [], {}, [], [], []
    mp = None
    try:
        for line in open(path):
            if '"e":"snap"' in line:
                d = json.loads(line)
                snaps.append((d["t"], d["gnd"], math.hypot(d["v"][0], d["v"][1]), d["o"], d["pov"]))
            elif '"e":"fire"' in line:
                d = json.loads(line)
                fires.setdefault(d["c"], []).append((d["t"], d["w"], d["o"]))
            elif '"e":"kill"' in line:
                kills.append(json.loads(line))
            elif '"e":"hit"' in line:
                d = json.loads(line); hits.append((d["t"], d.get("w")))
            elif '"e":"rail"' in line:
                d = json.loads(line); rails.append(d)
            elif '"e":"gamestate"' in line:
                g = json.loads(line); mp = g.get("map"); pov = g.get("clientnum")
    except Exception:
        return []
    if pov is None:
        return []
    import bisect
    st = [s[0] for s in snaps]

    def snap_at(t):
        i = min(max(bisect.bisect_left(st, t), 0), len(snaps) - 1)
        return snaps[i]
    out = []
    for k in kills:
        # v2: the view at the kill must be the recording client's own (in CA the camera follows a teammate after death)
        if k.get("attacker") == pov and k.get("target") != pov and k.get("mod") in KILLMOD and snap_at(k["t"])[4] == pov:
            s = snap_at(k["t"]); wep = KILLMOD[k["mod"]]
            ln = None
            if wep == "rail":
                rs = [r for r in rails if r.get("c") == pov and abs(r["t"] - k["t"]) <= 100]
                if rs:
                    ln = round(math.dist(rs[0]["from"], rs[0]["to"]))
            out.append({"demo": name, "map": mp, "weapon": wep, "kind": "kill", "t": k["t"] / 1000, "gnd": s[1],
                        "speed": round(s[2]), "len": ln, "target_air": k.get("air")})
    f = sorted(fires.get(pov, []))
    i = 0
    while i < len(f):
        j = i
        while j + 1 < len(f) and f[j + 1][1] == f[i][1] and f[j + 1][0] - f[j][0] <= 120:
            j += 1
        w = f[i][1]
        if w in (6, 8, 9, 11, 12, 13) and snap_at(f[i][0])[4] == pov:
            t0, t1 = f[i][0], f[j][0]
            dur = (t1 - t0) / 1000
            if dur >= (0.8 if w in (6, 8, 13) else 0.0):
                nh = sum(1 for h in hits if t0 <= h[0] <= t1 + 100 and h[1] == w)
                s = snap_at(t0)
                out.append({"demo": name, "map": mp, "weapon": W[w], "kind": "run", "t": t0 / 1000, "dur": round(dur, 2),
                            "shots": j - i + 1, "hits": nh, "gnd": s[1], "speed": round(s[2])})
        i = j + 1
    return out


def main():
    names = sorted(os.path.basename(p) for p in glob.glob(os.path.join(STEAM, "*j0n3*.dm_91")))
    with Pool(16) as pool:
        res = [r for rs in pool.imap_unordered(scan, names, chunksize=8) for r in rs]
    best = {}
    for wep in sorted(set(r["weapon"] for r in res)):
        rs = [r for r in res if r["weapon"] == wep]
        if wep == "rail":
            rs.sort(key=lambda r: (-(r["gnd"] or 0), -(r["len"] or 0)))
        elif wep in ("lg", "plasma", "chaingun"):
            rs.sort(key=lambda r: (-(r["hits"] or 0), -r.get("dur", 0)))
        elif wep in ("bfg", "nail", "prox"):
            rs.sort(key=lambda r: -r.get("shots", 0))
        else:
            rs.sort(key=lambda r: (-(r["gnd"] or 0), r["speed"]))
        best[wep] = {"count": len(rs), "top": rs[:25]}
    out = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "review/checks/ch13-scout-v2.json")
    json.dump(best, open(out, "w"), indent=1)
    for wep, b in best.items():
        print("%-9s %6d candidates; top: %s" % (wep, b["count"], b["top"][0] if b["top"] else None))


if __name__ == "__main__":
    main()
