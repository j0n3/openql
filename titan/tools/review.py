#!/usr/bin/python3 -I
"""Review material for Corvus, from takes/ into review/ (served read-only on :8765).

  review.py proxy  <take.mkv> [<take.mkv> ...]            1280x720 h264 proxy + contact sheet per take
  review.py flicker <A.mkv> <B.mkv> <out-name> --a-label "r_edgeChip 0" --b-label "r_edgeChip 1" [--period 0.8]
  review.py heat   <A.mkv> <B.mkv> <out-name> [--gain 8]  |A-B| amplified over a grey copy of A (dark->lime->white)
  review.py index                                         rewrite review/index.json from what is in review/

Proxies keep the take's path: takes/<chapter>/<shot>/<variant>.mkv -> review/proxies/<chapter>/<shot>/<variant>.mp4,
contact sheets -> review/sheets/<chapter>/<shot>/<variant>.jpg (4x3 frames spread over the take, frame number + demo
time printed on each). Never overwrites a different take's file: names follow the take names.
"""
import argparse, glob, json, os, subprocess, sys, time

ROOT = "/home/j0n3/showcase"
REVIEW = os.path.join(ROOT, "review")
FONT = os.path.join(ROOT, "build/content/pak01/fonts/Barlow-Bold.ttf")
LIME = "0xc0ff21"
X264 = ["-c:v", "libx264", "-preset", "medium", "-crf", "18", "-pix_fmt", "yuv420p", "-movflags", "+faststart"]


TAKES_ROOTS = [os.environ.get("SHOWCASE_TAKES", "/mnt/500ssd/showcase/takes"), os.path.join(ROOT, "takes")]


def rel_take(path):
    p = os.path.abspath(path)
    for root in TAKES_ROOTS:
        if p.startswith(root + os.sep):
            return p[len(root) + 1:]
    return os.path.basename(p)


def meta_of(take):
    j = os.path.splitext(take)[0] + ".json"
    return json.load(open(j)) if os.path.exists(j) else {}


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit("ffmpeg failed: %s\n%s" % (" ".join(cmd[:8]), r.stderr[-2000:]))


def nframes(path):
    r = subprocess.run(["ffprobe", "-v", "error", "-count_packets", "-select_streams", "v:0", "-show_entries",
                        "stream=nb_read_packets", "-of", "csv=p=0", path], capture_output=True, text=True)
    return int(r.stdout.strip())


def esc(s):
    return s.replace("\\", "\\\\").replace(":", "\\:").replace("'", "\\'")


def proxy(take):
    rel = os.path.splitext(rel_take(take))[0]
    out = os.path.join(REVIEW, "proxies", rel + ".mp4")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    run(["ffmpeg", "-v", "error", "-y", "-i", take, "-vf", "scale=1280:720:flags=lanczos", *X264, "-an", out])
    sheet(take, os.path.join(REVIEW, "sheets", rel + ".jpg"))
    return out


def sheet(take, out, cols=4, rows=3):
    os.makedirs(os.path.dirname(out), exist_ok=True)
    n = nframes(take)
    m = meta_of(take)
    fps = m.get("fps", 60)
    start, ts = float(m.get("start", 0)), float(m.get("timescale", 1))
    picks = [round(i * (n - 1) / (cols * rows - 1)) for i in range(cols * rows)]
    sel = "+".join("eq(n\\,%d)" % p for p in picks)
    # demo time of frame n: start + n / fps * timescale (no freezes in the test takes; with dc freeze it is timeline time)
    label = "drawtext=fontfile=%s:fontsize=22:fontcolor=white:box=1:boxcolor=0x0b0b0cc0:boxborderw=6:x=8:y=8:" \
            "text='f %%{n}':enable=0" % FONT
    vf = ("select='%s',scale=640:360:flags=lanczos," % sel +
          "drawtext=fontfile=%s:fontsize=22:fontcolor=white:box=1:boxcolor=0x0b0b0cc0:boxborderw=6:x=8:y=8:"
          "text='%%{eif\\:n\\:d}'," % FONT +
          "tile=%dx%d:padding=4:color=0x0b0b0c" % (cols, rows))
    # the drawtext n after select counts selected frames: print the real frame numbers in a sidecar instead
    run(["ffmpeg", "-v", "error", "-y", "-i", take, "-vf", vf, "-frames:v", "1", "-q:v", "3", out])
    side = {"take": rel_take(take), "frames": n, "grid": [cols, rows], "tiles_frame_numbers": picks,
            "tiles_demo_time_s": [round(start + p / fps * ts, 3) for p in picks],
            "label_on_tile": "index of the tile (0..%d), see tiles_frame_numbers" % (cols * rows - 1)}
    json.dump(side, open(os.path.splitext(out)[0] + ".json", "w"), indent=1)
    return out


def pill(label):
    return ("drawtext=fontfile=%s:fontsize=30:fontcolor=%s:box=1:boxcolor=0x0b0b0c:boxborderw=12:x=28:y=h-th-40:"
            "text='%s'" % (FONT, LIME, esc(label)))


def flicker(a, b, name, la, lb, period):
    out = os.path.join(REVIEW, "comp", name + "_flicker.mp4")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    fc = ("[0:v]scale=1280:720:flags=lanczos,%s[a];[1:v]scale=1280:720:flags=lanczos,%s[b];"
          "[a][b]overlay=enable='gte(mod(t\\,%g)\\,%g)':shortest=1" % (pill(la), pill(lb), 2 * period, period))
    run(["ffmpeg", "-v", "error", "-y", "-i", a, "-i", b, "-filter_complex", fc, *X264, "-an", out])
    json.dump({"a": rel_take(a), "b": rel_take(b), "a_label": la, "b_label": lb, "period_s": period,
               "order": "A for the first %g s, then B, alternating" % period},
              open(os.path.splitext(out)[0] + ".json", "w"), indent=1)
    return out


def heat(a, b, name, gain, floor=2):
    """|A-B| (luma), amplified, coloured dark -> lime -> white, added over a darkened grey copy of A."""
    out = os.path.join(REVIEW, "comp", name + "_heat.mp4")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    # d = |dY| x gain (0..255); colour ramp dark -> lime #c0ff21 (at 160) -> white (255)
    cr = "if(lt(val\\,160)\\,val*192/160\\,192+(val-160)*63/95)"
    cg = "if(lt(val\\,160)\\,val*255/160\\,255)"
    cb = "if(lt(val\\,160)\\,val*33/160\\,33+(val-160)*222/95)"
    fc = ("[0:v]format=yuv420p,split[a1][a2];[1:v]format=yuv420p[b];"
          "[a1][b]blend=all_mode=difference,lutyuv=y='clip((val-%g)*%g,0,255)':u=128:v=128,"
          "scale=in_range=full:out_range=full,format=gbrp,lutrgb=r='%s':g='%s':b='%s'[h];"
          "[a2]lutyuv=y='16+(val-16)*0.35':u=128:v=128,format=gbrp[g];"
          "[g][h]blend=all_mode=lighten,format=yuv420p,scale=1280:720:flags=lanczos,%s"
          % (floor, gain, cr.replace("\\,", ","), cg.replace("\\,", ","), cb.replace("\\,", ","), pill("heat x%g" % gain)))
    run(["ffmpeg", "-v", "error", "-y", "-i", a, "-i", b, "-filter_complex", fc, *X264, "-an", out])
    json.dump({"a": rel_take(a), "b": rel_take(b), "gain": gain,
               "noise_floor": floor, "what": "luma (|A-B| - noise_floor) x gain, coloured dark -> lime -> white, max-blended over a grey copy of A at 35%; noise_floor = the run-to-run difference of two captures of the same variant (|dY| <= 2)"},
              open(os.path.splitext(out)[0] + ".json", "w"), indent=1)
    return out


def item_note(rel, notes):
    """The note of the longest key that rel starts with (keys: paths or path prefixes in review/item-notes.json)."""
    best = ""
    for k in notes:
        if rel.startswith(k) and len(k) > len(best):
            best = k
    return notes.get(best, "") if best else ""


class _ReviewLock:
    """review/index.json and review/item-notes.json are shared with other units: every
    read-modify-write of them holds this lock and writes atomically."""

    def __enter__(self):
        import fcntl
        self.f = open(os.path.join(REVIEW, ".index.lock"), "a")
        fcntl.flock(self.f, fcntl.LOCK_EX)
        return self

    def __exit__(self, *a):
        import fcntl
        fcntl.flock(self.f, fcntl.LOCK_UN)
        self.f.close()


def _write_json(path, obj):
    tmp = path + ".tmp%d" % os.getpid()
    with open(tmp, "w") as f:
        json.dump(obj, f, indent=1, ensure_ascii=False)
    os.replace(tmp, path)


def add_notes(pairs):
    """pairs: [(path prefix, note)] -> review/item-notes.json (merged under the lock)"""
    with _ReviewLock():
        p = os.path.join(REVIEW, "item-notes.json")
        d = json.load(open(p)) if os.path.exists(p) else {}
        d.update(dict(pairs))
        _write_json(p, d)


def index():
    with _ReviewLock():
        _index()


def _index():
    items = []
    p_notes = os.path.join(REVIEW, "item-notes.json")
    item_notes = json.load(open(p_notes)) if os.path.exists(p_notes) else {}
    p_index = os.path.join(REVIEW, "index.json")
    old = {}
    old_notes = {}
    if os.path.exists(p_index):
        try:
            o = json.load(open(p_index))
            old = {i["path"]: i.get("note") for i in o.get("items", []) if i.get("note")}
            old_notes = o.get("notes", {})
        except (ValueError, KeyError):
            pass
    for p in sorted(glob.glob(os.path.join(REVIEW, "**", "*"), recursive=True)):
        if os.path.isdir(p) or p.endswith("index.json") or os.path.basename(p).startswith("."):
            continue
        rel = os.path.relpath(p, REVIEW)
        kind = rel.split(os.sep)[0]
        ext = os.path.splitext(p)[1]
        if ext not in (".mp4", ".jpg", ".json", ".md", ".mp3"):
            continue
        if rel == "item-notes.json" or ".tmp" in rel:
            continue
        if ext == ".json" and os.path.exists(os.path.splitext(p)[0] + ".mp4") or \
                ext == ".json" and os.path.exists(os.path.splitext(p)[0] + ".jpg"):
            continue  # sidecars are listed with their media
        it = {"path": rel, "kind": kind, "bytes": os.path.getsize(p),
              "modified": time.strftime("%Y-%m-%dT%H:%M:%S", time.localtime(os.path.getmtime(p)))}
        note = item_note(rel, item_notes) or old.get(rel)   # keep notes others wrote into index.json
        if note:
            it["note"] = note
        side = os.path.splitext(p)[0] + ".json"
        if ext in (".mp4", ".jpg") and os.path.exists(side):
            it["sidecar"] = os.path.relpath(side, REVIEW)
        items.append(it)
    notes_p = os.path.join(REVIEW, "notes.json")
    notes = dict(old_notes)
    if os.path.exists(notes_p):
        notes.update(json.load(open(notes_p)))
    _write_json(p_index, {"generated": time.strftime("%Y-%m-%dT%H:%M:%S%z"), "base_url": "http://titan.local:8765/",
                          "notes": notes, "items": items})
    print("%d items" % len(items))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest="cmd", required=True)
    x = s.add_parser("proxy"); x.add_argument("takes", nargs="+")
    x = s.add_parser("flicker"); x.add_argument("a"); x.add_argument("b"); x.add_argument("name")
    x.add_argument("--a-label", default="OFF"); x.add_argument("--b-label", default="ON")
    x.add_argument("--period", type=float, default=0.8)
    x = s.add_parser("heat"); x.add_argument("a"); x.add_argument("b"); x.add_argument("name")
    x.add_argument("--gain", type=float, default=8)
    s.add_parser("index")
    x = s.add_parser("note", help="add/replace item notes (path prefix + text) under the shared lock, then reindex")
    x.add_argument("pairs", nargs="+", help="prefix=note text ...")
    a = p.parse_args()
    if a.cmd == "proxy":
        for t in a.takes:
            print(proxy(t))
    elif a.cmd == "flicker":
        print(flicker(a.a, a.b, a.name, a.a_label, a.b_label, a.period))
    elif a.cmd == "heat":
        print(heat(a.a, a.b, a.name, a.gain))
    elif a.cmd == "note":
        add_notes([tuple(x.split("=", 1)) for x in a.pairs])
        index()
    else:
        index()


if __name__ == "__main__":
    main()
