#!/usr/bin/env python3
"""moment_geom.py <demo-base> <t> [window] - recording client vs its victim around a kill: positions, aim, distance (from index_raw)."""
import json, math, sys
IDX = "/mnt/4TB/ioquakelive-videos/index_raw/"
name, T = sys.argv[1], float(sys.argv[2]) * 1000
win = float(sys.argv[3]) * 1000 if len(sys.argv) > 3 else 1500
rows, own = [], None
for line in open(IDX + name + ".jsonl"):
    if line.startswith('{"e":"gamestate"'):
        own = json.loads(line)["clientnum"]
    i = line.find('"t":')
    if i < 0:
        continue
    t = int(line[i + 4:line.index(',', i)])
    if T - win <= t <= T + 400:
        rows.append(json.loads(line))
kill = [r for r in rows if r["e"] == "kill" and r.get("attacker") == own and abs(r["t"] - T) <= 200]
vic = kill[0]["target"] if kill else None
print("own", own, "victim", vic, "kill", kill[:1])
for r in rows:
    if r["e"] == "snap" and r["t"] % 250 == 0:
        p = next((q for q in rows if q["e"] == "pl" and q["c"] == vic and q["t"] == r["t"]), None)
        d = round(math.dist(r["o"], p["o"])) if p else None
        print(r["t"] / 1000, "own", r["o"], "aim", r["a"], "w", r["w"], "pov", r["pov"], "| victim", p["o"] if p else None, "d", d)
    elif r["e"] == "fire" and r["c"] == own:
        print("   fire", r["t"] / 1000, "w", r["w"])
