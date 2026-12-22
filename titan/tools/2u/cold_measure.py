"""Cold open v4 (second unit): floors and layer steps on the frozen orbit.
|dY| luma at 1280x720 on the same frames of every take (every 60th frame, 0..1140, plus 0..59 every 10 for the
TAA history), each file streamed once.  Floors: launch-to-launch repeats (-nextb) of base, L1 and L9, same build
(build-next 2358b389), same codec (nvenc-master, as the 00b3 takes).  Writes review/checks/stock/cold-v4-steps.json."""
import json, subprocess
import numpy as np
A = "/home/j0n3/showcase/overflow/takes/00-cold/00b3-orbit-layers-3s"
R = "/home/j0n3/showcase/overflow-2u/takes/00-cold/00b3-orbit-layers-3s"
ST = "/home/j0n3/showcase/overflow/takes/00-cold/00b-orbit-ends-v2-stock3/stock.mkv"
LO = "/home/j0n3/showcase/overflow-2u/takes/00-cold/00f-orbit-lowest/lowest-next.mkv"
IDX = sorted(set(list(range(0, 60, 10)) + list(range(0, 1200, 60))))
_c = {}
def frames(p):
    if p in _c:
        return _c[p]
    sel = "+".join(f"eq(n\\,{i})" for i in IDX)
    cmd = ["ffmpeg", "-v", "error", "-threads", "4", "-i", p, "-vf", f"select={sel},scale=1280:720", "-fps_mode", "passthrough",
           "-frames:v", str(len(IDX)), "-pix_fmt", "gray", "-f", "rawvideo", "-"]
    pr = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    out = []
    while len(out) < len(IDX):
        b = pr.stdout.read(1280 * 720)
        if len(b) < 1280 * 720:
            break
        out.append(np.frombuffer(b, np.uint8).reshape(720, 1280).astype(np.float32))
    pr.stdout.close(); pr.wait()
    assert len(out) == len(IDX), (p, len(out))
    if len(_c) > 6:
        _c.pop(next(iter(_c)))
    _c[p] = out
    return out
def d(a, b):
    fa, fb = frames(a), frames(b)
    m = [float(np.abs(x - y).mean()) for x, y in zip(fa, fb)]
    g = [float(100 * (np.abs(x - y) > 8).mean()) for x, y in zip(fa, fb)]
    return {"frames": IDX, "mean": [round(v, 2) for v in m], "px_gt8": [round(v, 1) for v in g]}
V = ["base", "L1-lava", "L2-lights", "L3-smoke", "L4-ao", "L5-blood", "L6-weapons", "L7-flare", "L8-edges", "L9-grade"]
P = {v: f"{A}/{v}.mkv" for v in V}
out = {"floor": {v: d(P[v], f"{R}/{v}-nextb.mkv") for v in ("base", "L1-lava", "L9-grade")},
       "steps": {"Lowest -> STOCK": d(LO, ST), "STOCK -> OPENQL base": d(ST, P["base"]), "STOCK -> OPENQL (L1)": d(ST, P["L1-lava"])}}
for a, b in zip(V, V[1:]):
    out["steps"][f"{a} -> {b}"] = d(P[a], P[b])
out["steps"]["STOCK -> full (L9)"] = d(ST, P["L9-grade"])
json.dump(out, open("/home/j0n3/showcase/review/checks/stock/cold-v4-steps.json", "w"), indent=1)
fl = {k: v["mean"] for k, v in out["floor"].items()}
print("floors (mean |dY| per frame):"); [print(" ", k, v) for k, v in fl.items()]
worst = [max(x) for x in zip(*fl.values())]
for k, v in out["steps"].items():
    r = [round(s / max(w, 1e-6), 1) for s, w in zip(v["mean"], worst)]
    print(f"{k:34} mean {min(v['mean']):6.2f}-{max(v['mean']):6.2f}  ratio/floor {min(r):5.1f}-{max(r):5.1f}  px>8 {min(v['px_gt8']):.1f}-{max(v['px_gt8']):.1f}")
