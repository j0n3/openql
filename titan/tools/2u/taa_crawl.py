"""07d r_taa: temporal crawl in the loupe region. The camera path is identical in every take, so motion is
shared; what differs between takes in the frame-to-frame |dY| is edge shimmer.  crawl = mean |Y(t)-Y(t-1)|
over the loupe window (take 2.5-4.0 s, frames 150-240), ROI = the loupe source region at 1280x720.
floor = |crawl(taa1) - crawl(taa1 repeat)|.  Streams frames, never holds a video."""
import subprocess, json, numpy as np
O = "/home/j0n3/showcase/overflow-2u/takes/07-screenspace"
X0, Y0, X1, Y1 = 11, 76, 395, 415
def crawl(p, ss=2.5, n=91):
    cmd = ["ffmpeg", "-v", "error", "-threads", "4", "-ss", f"{ss}", "-i", p, "-vf", "scale=1280:720",
           "-frames:v", str(n), "-pix_fmt", "gray", "-f", "rawvideo", "-"]
    pr = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    prev, vals = None, []
    while True:
        b = pr.stdout.read(1280 * 720)
        if len(b) < 1280 * 720: break
        f = np.frombuffer(b, np.uint8).reshape(720, 1280)[Y0:Y1, X0:X1].astype(np.float32)
        if prev is not None: vals.append(float(np.abs(f - prev).mean()))
        prev = f
    pr.wait(); return float(np.mean(vals)), len(vals)
r = {k: crawl(p) for k, p in {"stock": f"{O}/07d-taa-pan-clean-stock/stock.mkv", "taa0": f"{O}/07d-taa-pan-clean/taa0-next.mkv",
     "taa1": f"{O}/07d-taa-pan-clean/taa1-next.mkv", "taa1b": f"{O}/07d-taa-pan-clean/taa1-nextb.mkv"}.items()}
r["floor"] = abs(r["taa1"][0] - r["taa1b"][0]); r["step"] = r["taa0"][0] - r["taa1"][0]
r["ratio"] = r["step"] / max(r["floor"], 1e-6)
print(json.dumps(r, indent=1)); json.dump(r, open("/home/j0n3/showcase/review/checks/stock/steps/taa-crawl-next.json", "w"), indent=1)
