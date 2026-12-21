#!/usr/bin/env python3
"""scout_2u_r2.py - second unit, director's notes on 05a and 06c: moments from the raw demo index
(index_raw/*.jsonl, read only) over the Steam demos the capture home can play.

05a (cg_lightFx hook): a rocket (w5) whose shooter fired it in the snapshot (fire event), whose missile entity
  is logged once only between fire and impact (a second "missile" event = it left and re-entered the snapshot),
  that ends in a hit on a player, and where shooter and target are in every snapshot from 1.5 s before the
  fire to 1.0 s after the impact (POV counts as present).  Flight 0.25-0.9 s.

06c (r_smokeTurbulence): a lingering cloud with traffic.  Cloud = >= 4 missile trails (rocket/grenade paths,
  sampled every 25 ms) through a 220-unit ball within 3 s before T; traffic = players inside the ball in the
  2.5 s after T, and missiles or rails crossing it in the same window; everyone involved continuously in the
  snapshot.  Writes review/checks/stock/scout-2u-r2.json.  Player names are not read or written.
"""
import bisect, json, math, os, sys
from multiprocessing import Pool

IDX = "/mnt/4TB/ioquakelive-videos/index_raw"
STEAM = "/home/j0n3/showcase/home-seed-clean/baseq3/demos/steam"
OUT = "/home/j0n3/showcase/review/checks/stock/scout-2u-r2.json"


def d3(a, b): return math.dist(a, b)


def seg_dist(p, a, b):
    ab = [b[i] - a[i] for i in range(3)]; ap = [p[i] - a[i] for i in range(3)]
    L = sum(x * x for x in ab)
    t = 0 if L == 0 else max(0, min(1, sum(ab[i] * ap[i] for i in range(3)) / L))
    return d3(p, [a[i] + ab[i] * t for i in range(3)])


def scan(name):
    path = os.path.join(IDX, name[:-6] + ".jsonl")
    if not os.path.exists(path):
        return []
    snaps, pl, fires, missiles, ends, rails, mp = [], {}, [], {}, {}, [], None
    pov = None
    try:
        for line in open(path):
            if '"e":"pl"' in line:
                d = json.loads(line); pl.setdefault(d["c"], []).append((d["t"], d["o"], d["dead"]))
            elif '"e":"snap"' in line:
                d = json.loads(line); pov = d["pov"]; snaps.append((d["t"], d["o"]))
            elif '"e":"fire"' in line:
                d = json.loads(line); fires.append(d)
            elif '"e":"missile"' in line:
                d = json.loads(line); missiles.setdefault(d["n"], []).append(d)
            elif '"e":"hit"' in line or '"e":"miss"' in line:
                d = json.loads(line); d["kind"] = d["e"]; ends.setdefault(d["n"], []).append(d)
            elif '"e":"rail"' in line:
                rails.append(json.loads(line))
            elif '"e":"gamestate"' in line:
                mp = json.loads(line).get("map")
    except Exception:
        return []
    if not snaps:
        return []
    st = [s[0] for s in snaps]
    dt = 25 if len(st) < 3 else max(10, sorted(st[i + 1] - st[i] for i in range(min(200, len(st) - 1)))[len(st[:200]) // 2])
    plt = {c: [x[0] for x in v] for c, v in pl.items()}

    def present(c, t0, t1):
        if c == pov:
            return True
        ts = plt.get(c)
        if not ts:
            return False
        i = bisect.bisect_left(ts, t0 - dt)
        if i >= len(ts) or ts[i] > t0 + dt:
            return False
        prev = ts[i]
        while i < len(ts) and ts[i] <= t1:
            if ts[i] - prev > 2.5 * dt:
                return False
            prev = ts[i]; i += 1
        return prev >= t1 - 2.5 * dt

    def pos(c, t):
        if c == pov:
            i = min(bisect.bisect_left(st, t), len(st) - 1); return snaps[i][1]
        ts = plt.get(c) or []
        if not ts:
            return None
        i = min(bisect.bisect_left(ts, t), len(ts) - 1); return pl[c][i][1]

    # missile flights: first event -> its end (same entity number, end after start)
    flights = []
    for n, evs in missiles.items():
        evs.sort(key=lambda e: e["t"]); en = sorted(ends.get(n, []), key=lambda e: e["t"])
        for k, m in enumerate(evs):
            nxt = evs[k + 1]["t"] if k + 1 < len(evs) else 1e18
            e = next((x for x in en if m["t"] <= x["t"] < nxt + 2000), None)
            if e is None:
                continue
            relogged = any(m["t"] < x["t"] <= e["t"] for x in evs)
            flights.append({"n": n, "w": m["w"], "t0": m["t"], "t1": e["t"], "o0": m["o"], "o1": e["o"], "v": m["d"],
                            "end": e["kind"], "target": e.get("target"), "relogged": relogged})
    out = []
    # ---- 05a ----
    for f in flights:
        if f["w"] != 5 or f["end"] != "hit" or f["relogged"] or f["target"] is None:
            continue
        fl = (f["t1"] - f["t0"]) / 1000
        if not (0.25 <= fl <= 0.9):
            continue
        fire = next((x for x in fires if x["w"] == 5 and abs(x["t"] - f["t0"]) <= 50 and d3(x["o"], f["o0"]) < 64), None)
        if fire is None:
            continue
        sh, tg = fire["c"], f["target"]
        if sh == tg or not present(sh, f["t0"] - 1500, f["t1"] + 1000) or not present(tg, f["t0"] - 1500, f["t1"] + 1000):
            continue
        dist = d3(f["o0"], f["o1"])
        out.append({"kind": "05a", "demo": name, "map": mp, "fire": f["t0"] / 1000, "impact": f["t1"] / 1000,
                    "flight": round(fl, 3), "dist": round(dist), "shooter": sh, "target": tg, "missile": f["n"],
                    "pov_is_shooter": sh == pov, "from": f["o0"], "to": f["o1"],
                    "score": round((1.0 if 450 <= dist <= 900 else 0.5) + (0.3 if sh != pov else 0), 2)})
    # ---- 06c ----
    paths = []   # (t, point, flight index)
    for i, f in enumerate(flights):
        if f["w"] not in (4, 5) or f["relogged"]:
            continue
        T0, T1 = f["t0"], f["t1"]
        for t in range(T0, T1 + 1, 25):
            a = (t - T0) / max(1, T1 - T0)
            paths.append((t, [f["o0"][j] + (f["o1"][j] - f["o0"][j]) * a for j in range(3)], i))
    paths.sort(key=lambda p: p[0]); pt = [p[0] for p in paths]
    seen = []
    fsorted = sorted(flights, key=lambda g: g["t0"]); ft0 = [g["t0"] for g in fsorted]
    for f in flights:
        if f["w"] not in (4, 5) or f["relogged"]:
            continue
        T, C = f["t1"], f["o1"]                # cloud centre: where a trail ends; T = that impact
        i0, i1 = bisect.bisect_left(pt, T - 3000), bisect.bisect_right(pt, T)
        trails = {paths[k][2] for k in range(i0, i1) if d3(paths[k][1], C) < 220}
        if len(trails) < 4:
            continue
        if any(s["demo"] == name and abs(s["T"] - T / 1000) < 3 for s in seen):
            continue
        # traffic after T
        walkers = []
        for c, rows in pl.items():
            ts = plt[c]; a, b = bisect.bisect_left(ts, T), bisect.bisect_right(ts, T + 2500)
            inside = sum(1 for r in rows[a:b] if not r[2] and d3(r[1], C) < 220)
            if inside >= 4 and present(c, T - 500, T + 2500):
                walkers.append(c)
        a, b = bisect.bisect_right(ft0, T), bisect.bisect_right(ft0, T + 2500)
        cross_m = [g for g in fsorted[a:b] if seg_dist(C, g["o0"], g["o1"]) < 200]
        cross_r = [r for r in rails if T < r["t"] <= T + 2500 and seg_dist(C, r["from"], r["to"]) < 200]
        if not walkers or not (cross_m or cross_r):
            continue
        if any(s["demo"] == name and abs(s["T"] - T / 1000) < 3 for s in seen):
            continue
        rec = {"kind": "06c", "demo": name, "map": mp, "T": T / 1000, "centre": [round(x) for x in C],
               "trails": len(trails), "walkers": walkers, "missiles_after": len(cross_m), "rails_after": len(cross_r),
               "pov_dist": round(d3(pos(pov, T), C)),
               "score": len(trails) + 2 * len(walkers) + 1.5 * len(cross_m) + 1.5 * len(cross_r)}
        seen.append(rec); out.append(rec)
    return out


def scan_named(n):
    try:
        return n, scan(n)
    except Exception as e:
        sys.stderr.write(f"{n}: {e}\n"); return n, []


if __name__ == "__main__":
    names = sorted(n for n in os.listdir(STEAM) if n.endswith(".dm_91"))
    PART = OUT + ".part.jsonl"; DONE = OUT + ".done.txt"
    done = set(open(DONE).read().split()) if os.path.exists(DONE) else set()
    todo = [n for n in names if n not in done]
    with Pool(6, maxtasksperchild=50) as p, open(PART, "a") as fp, open(DONE, "a") as fd:
        for k, (n, rs) in enumerate(p.imap_unordered(scan_named, todo, chunksize=4)):
            for r in rs:
                fp.write(json.dumps(r) + "\n")
            fd.write(n + "\n"); fp.flush(); fd.flush()
            if k % 100 == 0:
                print(k, "/", len(todo), flush=True)
    res = [json.loads(l) for l in open(PART)]
    a = sorted([r for r in res if r["kind"] == "05a"], key=lambda r: -r["score"])
    b = sorted([r for r in res if r["kind"] == "06c"], key=lambda r: -r["score"])
    json.dump({"05a": a[:200], "06c": b[:200], "counts": {"05a": len(a), "06c": len(b), "demos": len(names)}}, open(OUT, "w"), indent=1)
    print(len(names), "demos;", len(a), "05a candidates;", len(b), "06c candidates")
