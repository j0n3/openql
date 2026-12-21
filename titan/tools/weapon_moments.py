#!/usr/bin/env python3
"""weapon_moments.py - scan raw demo indexes (index_raw JSONL) for chapter 12/13 moments
where the demo player (pov) uses a weapon: LG / plasma / gauntlet bursts, rail shots and
rail kills, rocket misses on walls. Writes scout/12-13/weapon-moments.json.
usage: weapon_moments.py <demo names (no extension)>..."""
import json, math, os, sys

IDX = "/mnt/4TB/ioquakelive-videos/index_raw"
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "scout", "12-13", "weapon-moments.json")
W = {1: "gauntlet", 5: "rocket", 6: "lg", 7: "rail", 8: "plasma"}


def scan(name):
    pov = None
    runs = {6: [], 8: [], 1: []}
    cur = {}
    rails, kills, misses, own, fire_o = [], [], [], {}, {}
    snap = None
    for line in open(os.path.join(IDX, name + ".jsonl")):
        r = json.loads(line)
        e, t = r["e"], r.get("t", 0)
        if e == "gamestate":
            pov = r["clientnum"]
        elif e == "snap":
            snap = r
        elif e == "fire" and r.get("c") == pov:
            w = r.get("w")
            if w in runs:
                c = cur.get(w)
                if c and t - c[1] <= 120:
                    c[1] = t
                    c[2] += 1
                else:
                    if c and c[2] >= 6:
                        runs[w].append(tuple(c) + (c[3],))
                    cur[w] = [t, t, 1, r.get("o")]
            if w == 5:
                fire_o[t] = r.get("o")
        elif e == "missile" and r.get("w") == 5 and t in fire_o and fire_o[t]:
            d = math.dist(r["o"], fire_o[t])
            if d < 80 and (t not in own or d < own[t][1]):
                own[t] = (r["n"], d)
        elif e == "rail" and r.get("c") == pov:
            d = math.dist(r["from"], r["to"])
            rails.append({"t": t / 1000, "from": r["from"], "to": r["to"], "len": round(d)})
        elif e == "kill" and r.get("attacker") == pov and r.get("target") != pov:
            kills.append({"t": t / 1000, "mod": r.get("mod"), "target": r.get("target"), "o": r.get("o"),
                          "air": r.get("air"), "height": r.get("height")})
        elif e == "miss" and r.get("w") == 5:
            mine = [ft for ft, (n, _) in own.items() if n == r["n"] and 0 < t - ft < 6000]
            if mine:
                p = snap["o"] if snap else None
                misses.append({"t": t / 1000, "o": r["o"], "pov_dist": round(math.dist(p, r["o"])) if p else None})
    for w, c in cur.items():
        if c and c[2] >= 6:
            runs[w].append(tuple(c) + (c[3],))
    out = {"demo": name, "pov": pov}
    for w, rs in runs.items():
        out[W[w]] = sorted([{"t0": a / 1000, "t1": b / 1000, "shots": n, "o": o} for a, b, n, o, _ in rs],
                           key=lambda x: -(x["t1"] - x["t0"]))[:8]
    out["rails"] = rails
    out["rail_kills"] = [k for k in kills if k["mod"] == 10]
    out["rocket_misses"] = misses
    return out


res = []
for n in sys.argv[1:]:
    try:
        res.append(scan(n))
    except FileNotFoundError:
        print("no index:", n)
json.dump(res, open(OUT, "w"), indent=0)
for r in res:
    lg = r["lg"][0] if r["lg"] else None
    pg = r["plasma"][0] if r["plasma"] else None
    print(f"{r['demo'][:48]:48s} lg {lg and round(lg['t1']-lg['t0'],1)}s@{lg and lg['t0']}  pg {pg and round(pg['t1']-pg['t0'],1)}  "
          f"gaunt {len(r['gauntlet'])}  rails {len(r['rails'])} railkills {len(r['rail_kills'])}  rmiss {len(r['rocket_misses'])}")
