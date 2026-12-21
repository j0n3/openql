"""Measure the 05a / 06c re-shoot candidates (and the final takes): |dY| luma at 1280x720, every `step`-th frame,
each file streamed once (never held whole).  06c: central region (the camera aims at the cloud centre).
usage: python3 r2_measure.py 05a <shot> [<repeat-suffix>]   |   python3 r2_measure.py 06c <shot>"""
import json, subprocess, sys
import numpy as np
O = "/home/j0n3/showcase/overflow-2u/takes"

def frames(p, step):
    cmd = ["ffmpeg", "-v", "error", "-threads", "4", "-i", p, "-vf", f"select=not(mod(n\\,{step})),scale=1280:720",
           "-fps_mode", "passthrough", "-pix_fmt", "gray", "-f", "rawvideo", "-"]
    pr = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    out = []
    while True:
        b = pr.stdout.read(1280 * 720)
        if len(b) < 1280 * 720:
            break
        out.append(np.frombuffer(b, np.uint8).reshape(720, 1280).astype(np.float32))
    pr.wait()
    return out

def diff(a, b, crop=None):
    res = []
    for x, y in zip(a, b):
        d = np.abs(x - y)
        if crop:
            x0, y0, x1, y1 = crop; d = d[y0:y1, x0:x1]
        res.append((round(float(d.mean()), 2), round(float(100 * (d > 8).mean()), 1)))
    return res

kind, shot = sys.argv[1], sys.argv[2]
ch = "05-lights" if kind == "05a" else "06-smoke"
D = f"{O}/{ch}/{shot}"
step = 15
if kind == "05a":
    off, on = frames(f"{D}/off-next.mkv", step), frames(f"{D}/on-next.mkv", step)
    r = {"subject off->on": diff(off, on)}
    if len(sys.argv) > 3:
        r["floor on/on-" + sys.argv[3]] = diff(on, frames(f"{D}/on-{sys.argv[3]}.mkv", step))
else:
    C = (320, 180, 960, 540)
    t0, t1, t1b = (frames(f"{D}/{v}.mkv", step) for v in ("turb0-next", "turb1-next", "turb1-nextb"))
    r = {"subject turb0->1 (centre)": diff(t0, t1, C), "floor turb1/turb1b (centre)": diff(t1, t1b, C),
         "subject full": diff(t0, t1), "floor full": diff(t1, t1b)}
r["frame_step"] = step
print(json.dumps({shot: r}))
