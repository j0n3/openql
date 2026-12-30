#!/usr/bin/env python3
"""oly_checks.py - review material for a rendered Olympics cut.

  oly_checks.py EDL.json VIDEO OUT_DIR

Writes into OUT_DIR:
  contact-sheet.jpg      one frame per clip at mid-clip, labelled with clip name, take and timecode
  captions/<n>-<id>.jpg  a frame at the middle of every png overlay (caption / zone / title / end),
                         labelled with the clip, its take and the take's inventory event
  music-cues.txt         music_cues with absolute times (also in the master's .chapters.json)
  checks.json            the overlay -> clip -> take event table
"""
import importlib.util
import json
import os
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFont

edl_path, video, out = sys.argv[1:4]
spec = importlib.util.spec_from_file_location("edit", os.environ.get("EDIT_PY", "/home/j0n3/showcase/tools/edit.py"))
edit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(edit)
FPS = edit.FPS
edl = edit.load(edl_path)
inv = {t["id"]: t for t in json.load(open("/home/j0n3/showcase/olympics/inventory.json"))["takes"] if not t.get("superseded_by")}
FONT = "/home/j0n3/showcase/olympics/kit/comp/assets"
ttf = next((os.path.join(FONT, f) for f in sorted(os.listdir(FONT)) if f.lower().endswith(".ttf")), None)


def font(n):
    return ImageFont.truetype(ttf, n) if ttf else ImageFont.load_default()


def grab(t, w):
    h = w * 9 // 16
    raw = subprocess.run(["ffmpeg", "-v", "error", "-ss", f"{t:.3f}", "-i", video, "-frames:v", "1",
                          "-vf", f"scale={w}:{h}:flags=lanczos", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                         capture_output=True, check=True).stdout
    return Image.frombytes("RGB", (w, h), raw)


def mmss(t):
    return f"{int(t // 60)}:{t % 60:05.2f}"


os.makedirs(os.path.join(out, "captions"), exist_ok=True)

# contact sheet
clips = edl["clips"]
TW, TH, COLS = 480, 270, 8
rows = (len(clips) + COLS - 1) // COLS
sheet = Image.new("RGB", (TW * COLS, (TH + 34) * rows), (12, 12, 13))
d = ImageDraw.Draw(sheet)
for i, c in enumerate(clips):
    t = (c["start"] + c["frames"] / 2) / FPS
    x, y = (i % COLS) * TW, (i // COLS) * (TH + 34)
    sheet.paste(grab(t, TW), (x, y + 34))
    d.text((x + 6, y + 6), f"{i + 1:02d} {c['name']} [{c.get('take', '')}]  {mmss(t)}", fill=(192, 255, 33), font=font(17))
sheet.save(os.path.join(out, "contact-sheet.jpg"), quality=85)

# overlays
rows_ = []
for n, o in enumerate(edl["overlays"]):
    if o.get("type") != "png":
        continue
    t = (o["t0"] + o["t1"]) / 2
    c = next(c for c in clips if c["name"] == o["clip"])
    oid = os.path.splitext(os.path.basename(o["src"]))[0]
    ev = inv.get(c.get("take"), {}).get("event")
    im = grab(t, 1280)
    dd = ImageDraw.Draw(im)
    dd.rectangle((0, 690, 1280, 720), fill=(0, 0, 0))
    dd.text((8, 694), f"{mmss(t)}  overlay {oid}  on clip {c['name']} (take {c.get('take')}, event {ev})",
            fill=(255, 255, 0), font=font(18))
    f = os.path.join(out, "captions", f"{n:02d}-{oid}.jpg")
    im.save(f, quality=85)
    rows_.append({"t": round(t, 2), "overlay": oid, "clip": c["name"], "take": c.get("take"), "event": ev,
                  "match": (oid == f"cap-{ev}") if oid.startswith("cap-") else None, "frame": f})
json.dump(rows_, open(os.path.join(out, "checks.json"), "w"), indent=1)
with open(os.path.join(out, "music-cues.txt"), "w") as f:
    f.write("# music_cues, absolute film time (m:ss.ss / seconds), kind, note\n")
    for t, k, note in edit.music_cues(edl):
        f.write(f"{mmss(t)}\t{t:8.3f}\t{k}\t{note}\n")
print("captions:", sum(1 for r in rows_ if r["match"]), "match of", sum(1 for r in rows_ if r["match"] is not None))
