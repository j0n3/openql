#!/usr/bin/env python3
"""assemble.py [version] - the whole film from the latest version of every piece, in script order.

No music. Video is joined by stream copy (every piece is an edit.py master: HEVC 2560x1440 60 fps, same encoder settings);
audio is decoded and joined into one 24-bit FLAC (pieces mix 16- and 24-bit FLAC). The master is decoded once end
to end as a check. FILM_OUT overrides the output folder. One chapter marker per piece. A piece that has not
landed yet (the finale) is a titled black slate of its script length, encoded with edit.py's master settings.

  master  /mnt/500ssd/showcase/edit/film/film-rough-<version>.mkv   (+ .chapters.txt / .json)
  proxy   review/edit/film-rough-<version>.mp4 (1280x720)
"""
import json
import os
import subprocess
import sys

sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tmp", "kit-git", "comp"))

E = "/mnt/500ssd/showcase/edit"
H = os.path.join(ROOT, "edit")
OUT = os.environ.get("FILM_OUT") or os.path.join(E, "film")

PIECES = [  # (chapter name, master or ("slate", seconds, title, subtitle))
    ("00 · Cold open", H + "/00-cold/00-cold-rough-v3.mkv"),
    ("Title", E + "/00-graphics/g-title-rough-v2.mkv"),
    ("The map", E + "/00-graphics/g-map-rough-v1.mkv"),
    ("01 · Fixes and housekeeping", E + "/01-fixes/01-fixes-rough-v2.mkv"),
    ("02 · Demo and video tools", E + "/02-tools/02-tools-rough-v2.mkv"),
    ("03 · Sprites and HD materials", E + "/03-sprites/03-sprites-rough-v2.mkv"),
    ("04 · Colour grading", E + "/04-grading/04-grading-rough-v2.mkv"),
    ("Wave 2 · Light and matter", E + "/00-graphics/g-w12-rough-v1.mkv"),
    ("05 · Effect lights, shadows, volumetric light", E + "/05-lights/05-lights-rough-v2.mkv"),
    ("06 · Particles and smoke", E + "/06-smoke/06-smoke-rough-v2.mkv"),
    ("07 · Screen space: AO, TAA, bounce light", "/home/j0n3/showcase/overflow-2u/edit/07-screenspace/07-screenspace-rough-v3.mkv"),   # 07e lava arcs fixed (build-lavaswirl)
    ("08 · Map lights", E + "/08-lights/08-lights-rough-v2.mkv"),
    ("09 · Edge chips", H + "/09-edgechips/09-edgechips-rough-v3.mkv"),
    ("10 · Demo camera director", E + "/10-director/10-director-rough-v2.mkv"),
    ("Wave 3 · Built on top", E + "/00-graphics/g-w23-rough-v1.mkv"),
    ("11 · Lava and water", E + "/11-lava/11-lava-rough-v2.mkv"),
    ("12 · Blood, reflections, wet floors", E + "/12-blood/12-blood-rough-v2.mkv"),
    ("13 · Weapons", E + "/13-weapons/13-weapons-rough-v3.mkv"),
    ("14 · Spectator views, exposure per camera", "/home/j0n3/showcase/overflow/edit/14-spectator/14-spectator-rough-v4.mkv"),   # r_znear 4 retakes
    ("Finale", "/home/j0n3/showcase/overflow-2u/edit/15-finale/15-finale-rough-v2.mkv"),   # second unit, on /home (SSD < 15 GB)
    ("End card", E + "/00-graphics/g-endcard-a-rough-v2.mkv"),
]


U = "/home/j0n3/showcase/overflow-2u/edit"
PIECES_V4 = [  # film-rough-v4: the second unit's v4 chapters + the new cold open (it ends on the title), ch13 rebuild,
    # three-state chapters 08/09/12 (12 without 12b2: flat debris, FX-70 not validated); v3 pieces where nothing replaced them
    ("00 · Cold open", U + "/00-cold/00-cold-rough-v4.mkv"),   # layer-by-layer open, ends on the title
    ("The map", E + "/00-graphics/g-map-rough-v1.mkv"),
    ("01 · Fixes and housekeeping", E + "/01-fixes/01-fixes-rough-v2.mkv"),
    ("02 · Demo and video tools", E + "/02-tools/02-tools-rough-v2.mkv"),
    ("03 · Sprites and HD materials", U + "/03-sprites/03-sprites-rough-v4.mkv"),
    ("04 · Colour grading", U + "/04-grading/04-grading-rough-v4.mkv"),
    ("Wave 2 · Light and matter", E + "/00-graphics/g-w12-rough-v1.mkv"),
    ("05 · Effect lights, shadows, volumetric light", U + "/05-lights/05-lights-rough-v4.mkv"),
    ("06 · Particles and smoke", U + "/06-smoke/06-smoke-rough-v4.mkv"),
    ("07 · Screen space: AO, TAA, bounce light", "/home/j0n3/showcase/overflow/edit/07-screenspace/07-screenspace-rough-v4b.mkv"),   # 2u v4, line 07-04 trimmed
    ("08 · Map lights", E + "/08-lights/08-lights-rough-v3.mkv"),
    ("09 · Edge chips", E + "/09-edgechips/09-edgechips-rough-v4.mkv"),
    ("10 · Demo camera director", E + "/10-director/10-director-rough-v2.mkv"),
    ("Wave 3 · Built on top", E + "/00-graphics/g-w23-rough-v1.mkv"),
    ("11 · Lava and water", U + "/11-lava/11-lava-rough-v4.mkv"),
    ("12 · Blood, reflections, wet floors", E + "/12-blood/12-blood-rough-v3.mkv"),
    ("13 · Weapons", E + "/13-weapons/13-weapons-rough-v4.mkv"),
    ("14 · Spectator views, exposure per camera", "/home/j0n3/showcase/overflow/edit/14-spectator/14-spectator-rough-v4.mkv"),
    ("Finale", U + "/15-finale/15-finale-rough-v2.mkv"),
    ("End card", E + "/00-graphics/g-endcard-a-rough-v2.mkv"),
]

def probe(path):
    r = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration:stream=codec_name,width,height,"
                        "r_frame_rate,pix_fmt,sample_rate,channels,profile,color_space,color_primaries,color_transfer",
                        "-of", "json", path], capture_output=True, text=True, check=True)
    return json.loads(r.stdout)


def slate(seconds, title, sub, out, ref):
    import numpy as np
    from PIL import Image, ImageDraw
    import showcomp as S
    png = out[:-4] + ".png"
    im = Image.fromarray(S.backdrop())
    d = ImageDraw.Draw(im, "RGBA")
    S.draw_text(d, S.W / 2, S.H / 2 - 60, title, S.font(True, 200), (*S.LIME, 255), 24, "m")
    S.draw_text(d, S.W / 2, S.H / 2 + 120, sub, S.font(False, 52), (*S.OFFWHITE, 190), 2, "m")
    im.save(png)
    v = [s for s in ref["streams"] if s.get("width")][0]
    colors = []
    for k, opt in (("color_space", "-colorspace"), ("color_primaries", "-color_primaries"), ("color_transfer", "-color_trc")):
        if v.get(k) and v[k] != "unknown":
            colors += [opt, v[k]]
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-loop", "1", "-framerate", "60", "-i", png,
                    "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", "%.3f" % seconds,
                    "-vf", "format=yuv420p", "-c:v", "hevc_nvenc", "-preset", "p7", "-tune", "hq", "-rc", "constqp",
                    "-qp", "14", "-bf", "0", "-g", "60", *colors, "-c:a", "flac", "-ar", "48000", out], check=True)
    return out


def main():
    ver = sys.argv[1] if len(sys.argv) > 1 else "v1"
    os.makedirs(OUT, exist_ok=True)
    pieces = PIECES_V4 if ver == "v4" else PIECES
    if os.path.exists(os.path.join(OUT, "film-rough-%s.mkv" % ver)) and "--force" not in sys.argv:
        raise SystemExit("film-rough-%s.mkv already exists in %s (never overwritten without --force)" % (ver, OUT))
    ref = probe(pieces[2][1])
    files, chapters, t = [], [], 0.0
    for name, src in pieces:
        if isinstance(src, tuple):
            src = slate(src[1], src[2], src[3], os.path.join(OUT, "slate-%s.mkv" % name.lower()), ref)
        p = probe(src)
        v = [s for s in p["streams"] if s.get("width")][0]
        a = [s for s in p["streams"] if s.get("sample_rate")]
        key = (v["codec_name"], v["width"], v["height"], v["r_frame_rate"], v["pix_fmt"])
        if key != ("hevc", 2560, 1440, "60/1", "yuv420p") or not a or a[0]["codec_name"] != "flac" or a[0]["sample_rate"] != "48000":
            raise SystemExit("piece does not match the master format: %s %s" % (src, key))
        d = float(p["format"]["duration"])
        chapters.append({"title": name, "start": round(t, 3), "duration": round(d, 3), "src": src})
        files.append(src)
        t += d
    base = os.path.join(OUT, "film-rough-%s" % ver)
    lst = base + ".concat.txt"
    with open(lst, "w") as f:
        for p in files:
            f.write("file '%s'\n" % p.replace("'", "'\\''"))
    meta = base + ".ffmeta"
    with open(meta, "w") as f:
        f.write(";FFMETADATA1\ntitle=One Frame at a Time (rough %s)\n" % ver)
        for c in chapters:
            f.write("[CHAPTER]\nTIMEBASE=1/1000\nSTART=%d\nEND=%d\ntitle=%s\n" %
                    (round(c["start"] * 1000), round((c["start"] + c["duration"]) * 1000), c["title"]))
    master = base + ".mkv"
    # video: stream copy through the concat demuxer; audio: every piece decoded and joined by the concat filter
    # (the pieces' FLAC mixes 16- and 24-bit, which a stream-copied FLAC cannot switch mid-stream)
    ins = []
    for p in files:
        ins += ["-i", p]
    n = len(files)
    fc = "".join("[%d:a]aformat=sample_fmts=s32:sample_rates=48000:channel_layouts=stereo[a%d];" % (i + 1, i) for i in range(n))
    fc += "".join("[a%d]" % i for i in range(n)) + "concat=n=%d:v=0:a=1[aout]" % n
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "concat", "-safe", "0", "-i", lst, *ins, "-i", meta,
                    "-filter_complex", fc, "-map", "0:v", "-map", "[aout]", "-map_metadata", str(n + 1),
                    "-map_chapters", str(n + 1), "-c:v", "copy", "-c:a", "flac", "-sample_fmt", "s32",
                    "-bits_per_raw_sample", "24", master], check=True)
    chk = subprocess.run(["ffmpeg", "-v", "error", "-i", master, "-map", "0", "-f", "null", "-"], capture_output=True, text=True)
    if chk.stderr.strip():
        raise SystemExit("decode check failed:\n" + chk.stderr[-2000:])
    proxy = os.path.join(ROOT, "review/edit/film-rough-%s.mp4" % ver)
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", master, "-map", "0:v", "-map", "0:a", "-map_chapters", "0",
                    "-vf", "scale=1280:720:flags=lanczos", "-c:v", "libx264", "-preset", "fast", "-crf", "20",
                    "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", proxy], check=True)
    r = subprocess.run(["ffmpeg", "-nostats", "-i", master, "-map", "0:a", "-af", "ebur128=peak=true", "-f", "null", "-"],
                       capture_output=True, text=True)
    summ = [l.strip() for l in r.stderr.splitlines() if l.strip().startswith(("I:", "LRA:", "Peak:"))]
    info = {"version": ver, "duration_s": round(t, 3), "loudness": summ, "chapters": chapters, "master": master, "proxy": proxy}
    json.dump(info, open(base + ".chapters.json", "w"), indent=1)
    with open(base + ".chapters.txt", "w") as f:
        for c in chapters:
            f.write("%d:%05.2f  %s\n" % (c["start"] // 60, c["start"] % 60, c["title"]))
    print(json.dumps({k: info[k] for k in ("duration_s", "loudness")}))
    print(open(base + ".chapters.txt").read())


if __name__ == "__main__":
    main()
