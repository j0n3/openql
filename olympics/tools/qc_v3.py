#!/usr/bin/python3 -I
"""qc_v3.py - QC material for the Olympics v3 cut (besides oly_checks.py).

  qc_v3.py frames   <video> <edl.json> <out_dir>    check frames of the O-51 clips + brand card frames
  qc_v3.py audio    <master.mkv> <stems_dir> <plan.txt>   loudness per stem, voice over game RMS per line
  qc_v3.py detect   <video>                          blackdetect + freezedetect intervals

frames: for each O-51 clip (and 09g, unchanged) three frames (0.4 s in, middle, 0.4 s before the end) side by
side -> <out>/<n>-<clip>.jpg (labelled with film time and take second); brand-*.jpg = full 2560x1440 frames at the
middle of the title, a zone card, a caption on a third-person clip, a caption on a first-person HUD clip, the end card.
"""
import importlib.util, json, math, os, re, subprocess, sys

from PIL import Image, ImageDraw, ImageFont

spec = importlib.util.spec_from_file_location("edit", os.environ.get("EDIT_PY", "/home/j0n3/showcase/tools/edit.py"))
edit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(edit)
FPS = edit.FPS
O51 = ["03c", "03d", "03e", "04a", "04b", "07c", "08b", "09d", "09e", "09f", "09g", "09h", "09i", "10i"]
FONT = "/home/j0n3/showcase/olympics/kit/olympics/comp/brand/Geist-VF.ttf"


def grab(video, t, w=None):
    vf = ["-vf", "scale=%d:%d:flags=lanczos" % (w, w * 9 // 16)] if w else []
    W = w or 2560
    raw = subprocess.run(["ffmpeg", "-v", "error", "-ss", "%.3f" % t, "-i", video, "-frames:v", "1", *vf,
                          "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], capture_output=True, check=True).stdout
    return Image.frombytes("RGB", (W, W * 9 // 16), raw)


def mmss(t):
    return "%d:%05.2f" % (t // 60, t % 60)


def frames(video, edl_path, out):
    edl = edit.load(edl_path)
    os.makedirs(out, exist_ok=True)
    f = ImageFont.truetype(FONT, 20)
    rows = []
    for i, c in enumerate(edl["clips"]):
        if c.get("take") not in O51:
            continue
        t0, t1 = c["start"] / FPS, (c["start"] + c["frames"]) / FPS
        ts = [t0 + 0.4, (t0 + t1) / 2, t1 - 0.4]
        m = Image.new("RGB", (3 * 853, 480 + 30), (12, 12, 13))
        d = ImageDraw.Draw(m)
        for k, t in enumerate(ts):
            m.paste(grab(video, t, 853), (k * 853, 30))
            d.text((k * 853 + 6, 5), "%s  take %.2f s" % (mmss(t), c["in"] + (t - t0)), fill=(255, 255, 0), font=f)
        d.text((3 * 853 - 520, 5), "%02d %s [%s]" % (i + 1, c["name"], c["take"]), fill=(255, 255, 255), font=f)
        p = os.path.join(out, "%02d-%s.jpg" % (i + 1, c["name"]))
        m.save(p, quality=85)
        rows.append({"clip": c["name"], "take": c["take"], "film": [round(t0, 2), round(t1, 2)], "frame": p})
    # brand frames
    ovs = [o for o in edl["overlays"] if o.get("type") == "png"]
    pick = {}
    for o in ovs:
        oid = os.path.splitext(os.path.basename(o["src"]))[0]
        if oid == "title":
            pick.setdefault("title", o)
        elif oid == "end":
            pick.setdefault("end", o)
        elif oid.startswith("zone-"):
            pick.setdefault("zone", o)
        elif oid.startswith("cap-") and o.get("dy"):
            pick.setdefault("caption-hud", o)
        elif oid == "cap-strafe":
            pick["caption-3rd"] = o
    for k, o in pick.items():
        t = (o["t0"] + o["t1"]) / 2 if k != "end" else o["t0"] + 2.0
        p = os.path.join(out, "brand-%s.jpg" % k)
        grab(video, t).save(p, quality=92)
        rows.append({"brand": k, "overlay": os.path.basename(o["src"]), "clip": o["clip"], "t": round(t, 2), "frame": p})
    json.dump(rows, open(os.path.join(out, "frames.json"), "w"), indent=1)
    print("\n".join(r["frame"] for r in rows))


def loud(path, extra=()):
    r = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-i", path, *extra, "-af", "ebur128=peak=true",
                        "-f", "null", "-"], capture_output=True, text=True).stderr
    s = r[r.rfind("Summary:"):]
    g = lambda k: float(re.search(k + r":\s+(-?[\d.]+|-inf)", s).group(1).replace("-inf", "-999"))
    return {"I_LUFS": g("I"), "LRA": g("LRA"), "TP_dBTP": g("Peak")}


def rms_db(path, a, b):
    r = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-ss", "%.3f" % a, "-t", "%.3f" % (b - a), "-i", path,
                        "-af", "astats=measure_overall=RMS_level:measure_perchannel=none", "-f", "null", "-"],
                       capture_output=True, text=True).stderr
    m = re.findall(r"RMS level dB:\s+(-?[\d.]+|-inf)", r)
    return float(m[-1].replace("-inf", "-200")) if m else -200.0


def audio(master, stems, plan):
    res = {"master": loud(master, ["-map", "0:a"])}
    for f in sorted(os.listdir(stems)):
        if f.endswith(".wav"):
            res[f] = loud(os.path.join(stems, f))
    game = next(os.path.join(stems, f) for f in os.listdir(stems) if f.endswith("-game.wav"))
    voice = next(os.path.join(stems, f) for f in os.listdir(stems) if f.endswith("-voice.wav"))
    lines = []
    for m in re.finditer(r"^\s+(\d+):(\d+\.\d+)-(\d+):(\d+\.\d+)\s+(\d\d-\d\d)", open(plan).read(), re.M):
        a = int(m.group(1)) * 60 + float(m.group(2))
        b = int(m.group(3)) * 60 + float(m.group(4))
        v, g = rms_db(voice, a, b), rms_db(game, a, b)
        lines.append({"id": m.group(5), "t": [round(a, 2), round(b, 2)], "voice_rms": v, "game_rms": g,
                      "voice_over_game_db": round(v - g, 1)})
    res["voice_lines"] = lines
    print(json.dumps(res, indent=1))


def detect(video):
    r = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-i", video, "-vf",
                        "blackdetect=d=0.1:pix_th=0.10,freezedetect=n=-60dB:d=1.0", "-an", "-f", "null", "-"],
                       capture_output=True, text=True).stderr
    for l in r.splitlines():
        if "black_start" in l or "freeze_" in l:
            print(l.split("] ")[-1])


if __name__ == "__main__":
    a = sys.argv[1:]
    {"frames": lambda: frames(*a[1:4]), "audio": lambda: audio(*a[1:4]), "detect": lambda: detect(a[1])}[a[0]]()
