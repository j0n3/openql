#!/usr/bin/python3 -I
"""Scout the edge-chip montage: one game, every map's demo in turn with r_edgeChipDebug 2 (the renderer writes
home/baseq3/edgechip/<map>_cams.txt, the camera views of chipped edges the sweep uses), then N stills from
cameras spread over that list. Writes scout/09-edgechips/montage/<map>_<i>.jpg and cams.json (the camera of
every still).

  montage_scout.py shots/09-edgechips/montage-demos.json [--n 6] [--maps a,b]
"""
import argparse, json, os, shutil, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shoot  # noqa: E402

OUT = os.path.join(shoot.ROOT, "scout/09-edgechips/montage")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("demos")
    p.add_argument("--n", type=int, default=6)
    p.add_argument("--maps")
    a = p.parse_args()
    demos = json.load(open(a.demos))
    maps = a.maps.split(",") if a.maps else list(demos)
    os.makedirs(OUT, exist_ok=True)
    lat, live = shoot.load_look(shoot.DEFAULT_LOOK)
    cv = dict(lat)
    cv.update(live)
    cv["r_edgeChipDebug"] = "2"
    cams_out = {}
    side = os.path.join(OUT, "cams.json")
    if os.path.exists(side):
        cams_out = json.load(open(side))
    game = shoot.Game("montage-scout", (1280, 720))
    with shoot.GpuLock():
        try:
            game.start(cv)
            for m in maps:
                d = demos[m]
                demo = shoot.resolve_demo(d["demo"])
                shoot.log("%s: %s" % (m, demo))
                try:
                    game.load_demo(demo, live)
                except RuntimeError as e:
                    shoot.log("  skipped: %s" % e)
                    continue
                t = round(d["len"] * 0.4, 1)
                game.seek(t)
                camsf = os.path.join(shoot.BASEQ3, "edgechip", "%s_cams.txt" % m)
                if not os.path.exists(camsf):
                    shoot.log("  no cams file")
                    continue
                L = [l.split() for l in open(camsf) if len(l.split()) >= 6]
                picks = [L[int((i + 0.5) * len(L) / a.n)] for i in range(a.n)]
                for i, c in enumerate(picks):
                    x, y, z, pi, ya, fov = c[:6]
                    cam = "dc move 0 99999 %s,%s,%s %s,%s,%s %s linear %s,%s,0" % (x, y, z, x, y, z, fov, pi, ya)
                    game.send("dc clear")
                    game.send(cam)
                    name = "mscout_%d_%s_%d" % (os.getpid(), m, i)
                    game.send("wait 20; screenshotJPEG " + name)
                    src = os.path.join(shoot.BASEQ3, "screenshots", name + ".jpg")
                    end = time.time() + 20
                    while not os.path.exists(src) and time.time() < end:
                        time.sleep(0.1)
                    time.sleep(0.4)
                    dst = os.path.join(OUT, "%s_%d.jpg" % (m, i))
                    shutil.move(src, dst)
                    cams_out["%s_%d" % (m, i)] = {"map": m, "demo": d["demo"], "time": t, "camera": cam}
                json.dump(cams_out, open(side, "w"), indent=1)
        finally:
            game.stop()


if __name__ == "__main__":
    main()
