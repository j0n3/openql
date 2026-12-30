#!/usr/bin/python3 -I
"""oreview.py - review material for the Olympics film (served from review/olympics/ on :8765).

  oreview.py take <take.mkv> <id>     1280x720 h264 proxy (with the take's sound, AAC) -> review/olympics/proxies/<id>.mp4
                                      + contact sheet (8 frames, 4x2, labelled with the take second) -> sheets/<id>.jpg
  oreview.py all <inventory.json>     one frame per take, labelled -> sheets/_all.jpg
"""
import json, os, subprocess, sys

REVIEW = "/home/j0n3/showcase/review/olympics"
FONT = "/home/j0n3/showcase/build-oly/content/pak01/fonts/Barlow-Bold.ttf"


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit("ffmpeg failed: %s\n%s" % (" ".join(cmd[:10]), r.stderr[-1500:]))
    return r.stdout


def duration(p):
    return float(run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", p]).strip())


def has_audio(p):
    return bool(run(["ffprobe", "-v", "error", "-select_streams", "a", "-show_entries", "stream=index", "-of",
                     "csv=p=0", p]).strip())


def take(path, sid):
    os.makedirs(os.path.join(REVIEW, "proxies"), exist_ok=True)
    os.makedirs(os.path.join(REVIEW, "sheets"), exist_ok=True)
    out = os.path.join(REVIEW, "proxies", sid + ".mp4")
    a = ["-c:a", "aac", "-b:a", "160k"] if has_audio(path) else ["-an"]
    run(["ffmpeg", "-v", "error", "-y", "-i", path, "-vf", "scale=1280:720:flags=lanczos", "-c:v", "libx264",
         "-preset", "medium", "-crf", "20", "-pix_fmt", "yuv420p", "-movflags", "+faststart", *a, out])
    d = duration(path)
    n = 8
    ts = [round(0.05 + i * (d - 0.15) / (n - 1), 2) for i in range(n)]
    ins, fc = [], []
    for i, t in enumerate(ts):
        ins += ["-ss", "%.3f" % t, "-i", path]
        fc.append("[%d:v]trim=end_frame=1,scale=640:360:flags=lanczos,drawtext=fontfile=%s:text='%s  %.2f s':"
                  "x=8:y=8:fontsize=24:fontcolor=0xc0ff21:box=1:boxcolor=0x0b0b0cc0:boxborderw=6[v%d]"
                  % (i, FONT, sid, t, i))
    fc.append("".join("[v%d]" % i for i in range(n)) + "xstack=inputs=%d:layout=%s[o]" % (
        n, "|".join("%d_%d" % ((i % 4) * 640, (i // 4) * 360) for i in range(n))))
    sheet = os.path.join(REVIEW, "sheets", sid + ".jpg")
    run(["ffmpeg", "-v", "error", "-y", *ins, "-filter_complex", ";".join(fc), "-map", "[o]", "-frames:v", "1",
         "-q:v", "3", sheet])
    print(out, sheet)
    return out, sheet, ts


def all_sheet(inv_path):
    inv = json.load(open(inv_path))
    items = [x for x in inv["takes"]]
    cols = 6
    ins, fc = [], []
    for i, x in enumerate(items):
        t = x.get("poster_s", min(x["duration_s"] / 2, x["duration_s"] - 0.1))
        ins += ["-ss", "%.3f" % t, "-i", x["path"]]
        fc.append("[%d:v]trim=end_frame=1,scale=480:270:flags=lanczos,drawtext=fontfile=%s:text='%s':x=6:y=6:"
                  "fontsize=22:fontcolor=0xc0ff21:box=1:boxcolor=0x0b0b0cc0:boxborderw=5[v%d]" % (i, FONT, x["id"], i))
    n = len(items)
    while n % cols:
        fc.append("color=c=0x0b0b0c:s=480x270:d=1[v%d]" % n)
        n += 1
    fc.append("".join("[v%d]" % i for i in range(n)) + "xstack=inputs=%d:layout=%s[o]" % (
        n, "|".join("%d_%d" % ((i % cols) * 480, (i // cols) * 270) for i in range(n))))
    out = os.path.join(REVIEW, "sheets", "_all.jpg")
    run(["ffmpeg", "-v", "error", "-y", *ins, "-filter_complex", ";".join(fc), "-map", "[o]", "-frames:v", "1",
         "-q:v", "3", out])
    print(out)


if __name__ == "__main__":
    if sys.argv[1] == "take":
        take(sys.argv[2], sys.argv[3])
    else:
        all_sheet(sys.argv[2])
