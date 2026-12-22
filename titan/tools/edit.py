#!/usr/bin/env python3
"""edit.py - assemble a chapter from an EDL (json) into a 1440p60 master + 720p proxy.

  edit.py plan     edit/09-edgechips.json         timeline, voice placements, checks
  edit.py render   edit/09-edgechips.json [--proxy-only] [--from T --to T]
  edit.py stems    edit/09-edgechips.json         game (ducked) / voice / sfx stems as wav, for the music fitting
  edit.py chapters edit/00-cold.json edit/09-edgechips.json   film chapter list

Picture is composited frame by frame in RGB (numpy), reusing showcomp's
decoder, fonts and pill style, so a cut lands on an exact frame. Sound is one
ffmpeg graph: game sound of the clips that carry it, ducked under the voice
lines, plus the voice lines. See edit/README.md for the EDL format.
"""
import argparse
import hashlib
import json
import math
import os
import re
import subprocess
import sys
import time

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True  # keep the kit worktree clean
sys.path.insert(0, os.path.join(ROOT, "tmp", "kit-git", "comp"))
import showcomp as sc  # noqa: E402

W, H, FPS = sc.W, sc.H, sc.FPS
SR = 48000
BLACK = None


# --------------------------------------------------------------------------
# EDL loading and timeline
# --------------------------------------------------------------------------
def expand(s, env):
    if not isinstance(s, str):
        return s
    s = re.sub(r"\$\{(\w+)\}", lambda m: env[m.group(1)], s)
    return s if os.path.isabs(s) else os.path.join(ROOT, s)


def probe_duration(path):
    out = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration",
                          "-of", "default=nw=1:nk=1", path], capture_output=True, text=True, timeout=60)
    try:
        return float(out.stdout.strip())
    except ValueError:
        return 0.0


def has_audio(path):
    out = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a", "-show_entries",
                          "stream=index", "-of", "csv=p=0", path], capture_output=True, text=True, timeout=60)
    return bool(out.stdout.strip())


def fr(t):
    """seconds -> whole frames"""
    return int(round(t * FPS))


def load(path):
    edl = json.load(open(path))
    env = {k: (v if os.path.isabs(v) else os.path.join(ROOT, v)) for k, v in edl.get("vars", {}).items()}
    clips, t = [], 0
    names = {}
    for i, c in enumerate(edl["clips"]):
        c = dict(c)
        c["i"] = i
        c.setdefault("name", f"c{i}")
        tr = c.get("trans") or {"type": "cut"}
        if isinstance(tr, str):
            tr = {"type": tr}
        tr.setdefault("dur", {"cut": 0, "dissolve": 0.4, "dip": 0.6, "fade": 0.6}.get(tr["type"], 0))
        c["trans"] = tr
        if "black" in c:
            c["src"], c["in"], c["out"] = None, 0, c["black"]
        else:
            c["src"] = expand(c["src"], env)
            c.setdefault("in", 0.0)
            if "out" not in c:
                c["out"] = probe_duration(c["src"])
        hold = c.get("hold", 0.0)
        c["frames"] = fr(c["out"] - c["in"]) + fr(hold)
        ov = fr(tr["dur"]) if (tr["type"] == "dissolve" and clips) else 0
        t -= ov
        c["start"] = t                       # in frames
        t += c["frames"]
        g = c.get("game")
        if g is True:
            g = {"src": c["src"], "in": c["in"]}
        elif isinstance(g, dict):
            g = dict(g)
            g["src"] = expand(g["src"], env)
            g.setdefault("in", c["in"])
        c["game"] = g or None
        names[c["name"]] = c
        clips.append(c)
    total = t
    end = edl.get("end") or {}
    if end:
        end.setdefault("dur", 0.6)
    voices = []
    vdir = expand(edl.get("voice_dir", "tmp/kit-git/vo/pilot"), env)
    for v in edl.get("voice", []):
        v = dict(v)
        files = sorted(f for f in os.listdir(vdir) if f.startswith(v["id"] + "-") and f.endswith(".flac"))
        if not files:
            raise SystemExit(f"voice {v['id']}: no file in {vdir}")
        v["src"] = os.path.join(vdir, files[0])
        v["dur"] = probe_duration(v["src"])
        base = names[v["clip"]]["start"] / FPS if "clip" in v else 0.0
        v["t0"] = base + v.get("at", 0.0)
        v["t1"] = v["t0"] + v["dur"]
        voices.append(v)
    sfx = []
    sdir = expand(edl.get("sfx_dir", "audio/sfx"), env)
    for x in edl.get("sfx", []):
        x = dict(x)
        x["src"] = os.path.join(sdir, x["id"] + ".wav")
        if not os.path.exists(x["src"]):
            raise SystemExit(f"sfx {x['id']}: no {x['src']}")
        x["dur"] = probe_duration(x["src"])
        base = names[x["clip"]]["start"] / FPS if "clip" in x else 0.0
        x["t0"] = base + x.get("at", 0.0)
        if x.get("end_on"):                  # place it so it ENDS at `at` (risers into a cut)
            x["t0"] -= x["dur"]
        sfx.append(x)
    overlays = []
    for o in edl.get("overlays", []):
        o = dict(o)
        a = names[o["clip"]]["start"] / FPS + o.get("at", 0.0) if "clip" in o else o.get("at", 0.0)
        if "until_clip" in o:
            u = names[o["until_clip"]]
            b = (u["start"] + u["frames"]) / FPS
        else:
            b = a + o.get("dur", 3.0)
        o["t0"], o["t1"] = a, b
        overlays.append(o)
    edl.update(clips=clips, voices=voices, sfx=sfx, overlays=overlays, total=total, env=env, path=path, end=end)
    return edl


def markers(edl):
    return [(c["start"] / FPS, c["marker"]) for c in edl["clips"] if c.get("marker")]


CUE_KINDS = ("hit", "swell", "drop", "out")


def music_cues(edl):
    """music_cues: [{t | clip+at, kind: hit|swell|drop|out, note}] -> [(t_abs, kind, note)] sorted.
    No music in the cut: these mark where a score should land, for the fitting after picture lock."""
    by = {c["name"]: c for c in edl["clips"] if c.get("name")}
    out = []
    for q in edl.get("music_cues", []):
        if q.get("kind") not in CUE_KINDS:
            raise SystemExit(f"music cue {q}: kind must be one of {CUE_KINDS}")
        if "clip" in q:
            if q["clip"] not in by:
                raise SystemExit(f"music cue {q}: no clip {q['clip']}")
            t = by[q["clip"]]["start"] / FPS + q.get("at", 0.0)
        else:
            t = float(q["t"])
        out.append((round(t, 3), q["kind"], q.get("note", "")))
    return sorted(out)


def mmss(t):
    return f"{int(t // 60)}:{t % 60:05.2f}"


def plan(edl, out=sys.stdout):
    p = lambda *a: print(*a, file=out)  # noqa: E731
    p(f"{edl['id']}: {len(edl['clips'])} clips, {edl['total']} frames = {edl['total'] / FPS:.2f} s")
    p(f"{'start':>8} {'dur':>6}  {'trans':<12} {'game':<5} clip")
    warn = []
    for c in edl["clips"]:
        tr = c["trans"]
        trs = tr["type"] if tr["type"] == "cut" else f"{tr['type']} {tr['dur']:g}"
        src = "black" if c["src"] is None else os.path.relpath(c["src"], ROOT) if c["src"].startswith(ROOT) else c["src"]
        hold = f" +hold {c['hold']:g}" if c.get("hold") else ""
        p(f"{mmss(c['start'] / FPS):>8} {c['frames'] / FPS:6.2f}  {trs:<12} {'yes' if c['game'] else '-':<5} "
          f"{c['name']}: {src} [{c['in']:g}-{c['out']:g}]{hold}")
        if c["src"] is not None:
            d = probe_duration(c["src"])
            if c["out"] > d + 1e-3:
                warn.append(f"{c['name']}: out {c['out']} beyond source ({d:.2f} s)")
        if c["game"] and not has_audio(c["game"]["src"]):
            warn.append(f"{c['name']}: game source has no audio")
    p("voice:")
    vs = sorted(edl["voices"], key=lambda v: v["t0"])
    for i, v in enumerate(vs):
        p(f"  {mmss(v['t0']):>8}-{mmss(v['t1']):<8} {v['id']}  ({v['dur']:.2f} s)")
        if i and v["t0"] < vs[i - 1]["t1"] + 0.15:
            warn.append(f"voice {v['id']} starts {v['t0'] - vs[i - 1]['t1']:+.2f} s after {vs[i - 1]['id']} ends")
        if v["t1"] > edl["total"] / FPS:
            warn.append(f"voice {v['id']} runs past the end")
    if edl["sfx"]:
        p("sfx:")
        for x in sorted(edl["sfx"], key=lambda x: x["t0"]):
            p(f"  {mmss(max(0, x['t0'])):>8} {x['id']:<8} {x.get('gain', 0):+.0f} dB")
            if x["t0"] < 0:
                warn.append(f"sfx {x['id']} starts before 0")
    talk = sum(v["dur"] for v in vs)
    p(f"voice covers {talk:.1f} s of {edl['total'] / FPS:.1f} s ({100 * talk / max(1e-6, edl['total'] / FPS):.0f}%)")
    if music_cues(edl):
        p("music cues:")
        for t, k, n in music_cues(edl):
            p(f"  {mmss(t)}  {k:5s}  {n}")
    if markers(edl):
        p("markers:")
        for t, m in markers(edl):
            p(f"  {mmss(t)}  {m}")
    for w in warn:
        p("WARN", w)
    return warn


# --------------------------------------------------------------------------
# picture
# --------------------------------------------------------------------------
class Source:
    def __init__(self, c):
        self.c = c
        self.v = None
        if c["src"] is not None and os.path.splitext(c["src"])[1].lower() in sc.IMAGE_EXT:
            self.v = sc.StillClip(c["src"], duration=c["frames"] / FPS)
        elif c["src"] is not None:
            self.v = sc.VideoClip(c["src"], start=c["in"], duration=c["out"] - c["in"])
        self.raw = self.v
        # "state": [kind, text] or "states": [[t, kind, text], ...] - the three-state pill
        # (stock / openql / on) over a raw take, so a cut can tag takes without a comp
        ev = [(0.0, (c["state"][0], c["state"][1]))] if c.get("state") else \
             [(float(e[0]), (e[1], e[2])) for e in c.get("states", [])]
        if self.v is not None and ev:
            self.v = sc.states(self.v, ev)

    def frame(self, k):
        """k = frame index inside the clip; past out it holds the last frame."""
        if self.v is None:
            return np.zeros((H, W, 3), np.uint8)
        n = fr(self.c["out"] - self.c["in"])
        return self.v.frame(min(k, n - 1) / FPS)

    def close(self):
        if self.raw is not None and hasattr(self.raw, "_close"):
            self.raw._close()


def fade_mul(img, a):
    if a >= 0.999:
        return img
    return (img.astype(np.float32) * a + 0.5).astype(np.uint8)


def clip_gain(edl, c, k):
    """Picture gain (fade to/from black) of clip c at its frame k."""
    g = 1.0
    tr = c["trans"]
    if tr["type"] in ("dip", "fade") or (c["i"] == 0 and tr["type"] == "dissolve"):
        d = fr(tr["dur"] / 2 if tr["type"] == "dip" else tr["dur"])
        if d and k < d:
            g = min(g, (k + 1) / (d + 1))
    nxt = edl["clips"][c["i"] + 1] if c["i"] + 1 < len(edl["clips"]) else None
    tail = 0
    if nxt is not None and nxt["trans"]["type"] == "dip":
        tail = fr(nxt["trans"]["dur"] / 2)
    elif nxt is None and edl["end"]:
        tail = fr(edl["end"]["dur"])
    if tail and k >= c["frames"] - tail:
        g = min(g, (c["frames"] - k) / (tail + 1))
    return g


def dissolve_alpha(c, k):
    tr = c["trans"]
    if tr["type"] != "dissolve" or c["i"] == 0:
        return 1.0
    d = fr(tr["dur"])
    return 1.0 if k >= d else (k + 1) / (d + 1)


class TagOverlay:
    """A PR tag stacked on the right edge (cold-open build-up): '#11  lava'.
    Slides in from the right edge over `slide` frames (default 6) starting on its
    first frame, a lime flash fades after it; `scale` (default 1.25) sizes it."""

    def __init__(self, o):
        self.o = o
        k = o.get("scale", 1.25)           # round 5: tags 25% bigger
        fs = round(46 * k)
        f = sc.font(True, fs)
        fr_ = sc.font(False, fs)
        txt, sub = o["text"], o.get("sub", "")
        h, padx, gap = round(84 * k), round(34 * k), round(16 * k)
        w = padx * 2 + sc.text_w(txt, f) + (gap + sc.text_w(sub, fr_) if sub else 0)
        pad = 46
        self.size = (w, h, pad)
        self.tiles = {}

        def make(flash):
            def paint(d, ss):
                from PIL import Image, ImageDraw, ImageFilter
                box = (pad * ss, pad * ss, (pad + w) * ss, (pad + h) * ss)
                if flash > 0.01:
                    g = Image.new("RGBA", d._image.size, (0, 0, 0, 0))
                    sc.rrect(ImageDraw.Draw(g), box, h * ss / 2, fill=(*sc.LIME, int(170 * flash)))
                    g = g.filter(ImageFilter.GaussianBlur(14 * ss))
                    d._image.alpha_composite(g)
                sc.rrect(d, box, h * ss / 2, fill=(8, 8, 9, 176),
                         outline=(*sc.mix_c((255, 255, 255), sc.LIME, flash), int(36 + 200 * flash)),
                         width=int((2 + 1.5 * flash) * ss))
                cy = (pad + h / 2) * ss
                x = (pad + padx) * ss
                sc.draw_text(d, x, cy, txt, sc.font(True, fs * ss), (*sc.LIME, 255))
                if sub:
                    sc.draw_text(d, x + (sc.text_w(txt, f) + gap) * ss, cy, sub, sc.font(False, fs * ss),
                                 (*sc.OFFWHITE, 255))
            return np.asarray(sc.tile(w + 2 * pad, h + 2 * pad, paint))
        self.make = make

    def draw(self, frame, t):
        o = self.o
        u = (t - o["t0"])
        flash = max(0.0, 1.0 - u / (18 / FPS))
        key = round(flash * 18)
        if key not in self.tiles:
            self.tiles[key] = self.make(key / 18)
        w, h, pad = self.size
        slot = o.get("slot", 0)
        x = W - sc.M - w - pad
        y = sc.M + slot * (h + round(h * 0.21)) - pad
        # slide in from the right edge over `slide` frames (round 5: 6)
        n = o.get("slide", 6)
        if n:
            q = min(1.0, (u * FPS + 1) / n)
            x += (1 - sc.ease_out(q)) * (W - x)
        out = 1.0
        if o.get("fade_out", True):
            out = min(1.0, (o["t1"] - t) / (8 / FPS))
        sc.blit(frame, self.tiles[key], x, y, alpha=max(0.0, out))


def make_overlay(o):
    if o.get("type", "tag") == "tag":
        return TagOverlay(o)
    raise SystemExit(f"unknown overlay type {o.get('type')}")


# --------------------------------------------------------------------------
# sound
# --------------------------------------------------------------------------
def build_audio(edl, wav, t_from=0.0, t_to=None, stems=None):
    """mixed track to `wav`; with stems=<dir>: the three stems instead (game ducked under the voice, voice, sfx),
    so music can be fitted and ducked later"""
    a = edl.get("audio", {})
    game_db = a.get("game_db", -3.0)
    duck_db = a.get("duck_db", -9.0)
    voice_db = a.get("voice_db", 0.0)
    att, rel = a.get("duck_attack", 0.25), a.get("duck_release", 0.6)
    total = edl["total"] / FPS
    inputs, chains, gl, vl = [], [], [], []
    nin = 0
    for c in edl["clips"]:
        g = c["game"]
        if not g:
            continue
        dur = (c["out"] - c["in"])
        st = c["start"] / FPS
        idx, nin = nin, nin + 1
        inputs += ["-ss", f"{g['in']:.4f}", "-t", f"{dur:.4f}", "-i", g["src"]]
        f = [f"[{idx}:a]aformat=sample_fmts=fltp:sample_rates={SR}:channel_layouts=stereo",
             f"volume={game_db + c.get('game_db', 0.0):.2f}dB"]
        # sound follows the picture: dissolves cross-fade, dips fade through silence
        tr = c["trans"]
        fin = tr["dur"] if tr["type"] == "dissolve" else tr["dur"] / 2 if tr["type"] == "dip" else 0.02
        f.append(f"afade=t=in:st=0:d={max(fin, 0.02):.3f}")
        nxt = edl["clips"][c["i"] + 1] if c["i"] + 1 < len(edl["clips"]) else None
        fout = 0.03
        if nxt is not None and nxt["trans"]["type"] == "dissolve":
            fout = nxt["trans"]["dur"]
        elif nxt is not None and nxt["trans"]["type"] == "dip":
            fout = nxt["trans"]["dur"] / 2
        elif nxt is None and edl["end"]:
            fout = edl["end"]["dur"]
        if c.get("hold"):
            fout = max(fout, 0.3)
        f.append(f"afade=t=out:st={max(0.0, dur - fout):.3f}:d={fout:.3f}")
        ms = int(round(st * 1000))
        f.append(f"adelay={ms}|{ms}")
        chains.append(",".join(f) + f"[g{idx}]")
        gl.append(f"[g{idx}]")
    for v in edl["voices"]:
        idx, nin = nin, nin + 1
        inputs += ["-i", v["src"]]
        ms = int(round(v["t0"] * 1000))
        chains.append(f"[{idx}:a]aformat=sample_fmts=fltp:sample_rates={SR}:channel_layouts=stereo,"
                      f"volume={voice_db + v.get('db', 0.0):.2f}dB,adelay={ms}|{ms}[v{idx}]")
        vl.append(f"[v{idx}]")
    xl = []
    sfx_db = a.get("sfx_db", 0.0)
    for x in edl["sfx"]:
        idx, nin = nin, nin + 1
        inputs += ["-i", x["src"]]
        t0 = x["t0"]
        trim = f"atrim=start={-t0:.4f},asetpts=PTS-STARTPTS," if t0 < 0 else ""
        ms = int(round(max(0.0, t0) * 1000))
        chains.append(f"[{idx}:a]aformat=sample_fmts=fltp:sample_rates={SR}:channel_layouts=stereo,{trim}"
                      f"volume={sfx_db + x.get('gain', 0.0):.2f}dB,adelay={ms}|{ms}[x{idx}]")
        xl.append(f"[x{idx}]")
    # duck envelope: 1 - (1-g) * max_i ramp_i(t)
    g = 10 ** (duck_db / 20)
    ramps = [f"clip(min((t-{v['t0'] - att:.3f})/{att},({v['t1'] + rel:.3f}-t)/{rel}),0,1)" for v in edl["voices"]]
    env = "0"
    for r in ramps:
        env = r if env == "0" else f"max({env},{r})"
    duck = f"1-{1 - g:.5f}*{env}"
    sil = f"anullsrc=r={SR}:cl=stereo,atrim=0:{total:.4f}"
    chains.append(f"{sil}[s0]")
    gl.append("[s0]")
    chains.append(f"{''.join(gl)}amix=inputs={len(gl)}:normalize=0:duration=longest,"
                  f"asetnsamples=n=240,volume='{duck}':eval=frame[game]")
    chains.append(f"{sil}[s1]")
    vl.append("[s1]")
    chains.append(f"{''.join(vl)}amix=inputs={len(vl)}:normalize=0:duration=longest[voice]")
    chains.append(f"{sil}[s2]")
    xl.append("[s2]")
    chains.append(f"{''.join(xl)}amix=inputs={len(xl)}:normalize=0:duration=longest[sfx]")
    tt = total if t_to is None else t_to
    if stems:
        os.makedirs(stems, exist_ok=True)
        outs = []
        for k in ("game", "voice", "sfx"):
            chains.append(f"[{k}]atrim={t_from:.4f}:{tt:.4f},asetpts=PTS-STARTPTS[o{k}]")
            outs += ["-map", f"[o{k}]", "-c:a", "pcm_s24le", "-ar", str(SR), os.path.join(stems, f"{edl['id']}-{k}.wav")]
        cmd = ["ffmpeg", "-v", "error", "-y", *inputs, "-filter_complex", ";".join(chains), *outs]
        subprocess.run(cmd, check=True, timeout=900)
        return cmd
    chains.append(f"[game][voice][sfx]amix=inputs=3:normalize=0:duration=longest,"
                  f"alimiter=limit=0.89:level=false,atrim={t_from:.4f}:{tt:.4f},asetpts=PTS-STARTPTS[out]")
    cmd = ["ffmpeg", "-v", "error", "-y", *inputs, "-filter_complex", ";".join(chains),
           "-map", "[out]", "-c:a", "pcm_s24le", "-ar", str(SR), wav]
    subprocess.run(cmd, check=True, timeout=900)
    return cmd


# --------------------------------------------------------------------------
# render
# --------------------------------------------------------------------------
def write_chapters(edl, base):
    ms = markers(edl)
    info = {"id": edl["id"], "duration": edl["total"] / FPS, "frames": edl["total"],
            "markers": [{"t": round(t, 3), "title": m} for t, m in ms],
            "music_cues": [{"t": t, "kind": k, "note": n} for t, k, n in music_cues(edl)]}
    json.dump(info, open(base + ".chapters.json", "w"), indent=1)
    with open(base + ".chapters.txt", "w") as f:
        for t, m in ms:
            f.write(f"{int(t // 60)}:{int(t % 60):02d} {m}\n")
    meta = base + ".ffmeta"
    with open(meta, "w") as f:
        f.write(";FFMETADATA1\n")
        for j, (t, m) in enumerate(ms):
            e = ms[j + 1][0] if j + 1 < len(ms) else edl["total"] / FPS
            f.write(f"[CHAPTER]\nTIMEBASE=1/1000\nSTART={int(t * 1000)}\nEND={int(e * 1000)}\ntitle={m}\n")
    return meta


def render(edl, proxy_only=False, t_from=0.0, t_to=None, quiet=False):
    o = edl["output"]
    master = os.path.join(ROOT, o["master"])
    proxy = os.path.join(ROOT, o["proxy"])
    os.makedirs(os.path.dirname(master), exist_ok=True)
    os.makedirs(os.path.dirname(proxy), exist_ok=True)
    base = os.path.splitext(master)[0]
    meta = write_chapters(edl, base)
    with open(base + ".plan.txt", "w") as f:
        plan(edl, f)
    f0 = fr(t_from)
    f1 = edl["total"] if t_to is None else min(edl["total"], fr(t_to))
    wav = base + ".mix.wav"
    t0 = time.time()
    build_audio(edl, wav, f0 / FPS, f1 / FPS)
    tag = ",setparams=colorspace=bt709:color_primaries=bt709:color_trc=bt709:range=tv"
    vtag = ["-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709"]
    sc_ = "scale=out_color_matrix=bt709:out_range=tv:flags=lanczos+accurate_rnd+full_chroma_int"
    cmd = ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}",
           "-r", str(FPS), "-i", "-", "-i", wav, "-i", meta]
    if proxy_only:
        cmd += ["-filter_complex", f"[0:v]scale=1280:720:flags=lanczos:out_color_matrix=bt709:out_range=tv,format=yuv420p{tag}[hv]",
                "-map", "[hv]", "-map", "1:a", "-map_chapters", "2", "-c:v", "libx264", "-preset", "fast", "-crf", "20",
                *vtag, "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", proxy]
    else:
        cmd += ["-filter_complex",
                f"[0:v]split=2[p][q];[p]{sc_},format=yuv420p{tag}[mv];"
                f"[q]scale=1280:720:flags=lanczos:out_color_matrix=bt709:out_range=tv,format=yuv420p{tag}[hv]",
                "-map", "[mv]", "-map", "1:a", "-map_chapters", "2",
                "-c:v", "hevc_nvenc", "-preset", "p7", "-tune", "hq", "-rc", "constqp", "-qp", "14", "-bf", "0", "-g", "60",
                *vtag, "-c:a", "flac", master,
                "-map", "[hv]", "-map", "1:a", "-map_chapters", "2", "-c:v", "libx264", "-preset", "fast", "-crf", "20",
                *vtag, "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", proxy]
    enc = subprocess.Popen(cmd, stdin=subprocess.PIPE)
    clips = edl["clips"]
    open_src = {}
    ovs = [(o_, make_overlay(o_)) for o_ in edl["overlays"]]
    try:
        for n in range(f0, f1):
            t = n / FPS
            live = [c for c in clips if c["start"] <= n < c["start"] + c["frames"]]
            for i in list(open_src):
                if not any(c["i"] == i for c in live):
                    open_src.pop(i).close()
            frame = None
            for c in live:                   # later clips composite over earlier ones
                if c["i"] not in open_src:
                    open_src[c["i"]] = Source(c)
                k = n - c["start"]
                img = fade_mul(open_src[c["i"]].frame(k), clip_gain(edl, c, k))
                a = dissolve_alpha(c, k)
                if frame is None or a >= 0.999:
                    frame = img
                else:
                    frame = (frame.astype(np.float32) * (1 - a) + img.astype(np.float32) * a + 0.5).astype(np.uint8)
            if frame is None:
                frame = np.zeros((H, W, 3), np.uint8)
            if not frame.flags.writeable:
                frame = frame.copy()
            for o_, ov in ovs:
                if o_["t0"] <= t + 1e-9 < o_["t1"]:
                    ov.draw(frame, t)
            enc.stdin.write(np.ascontiguousarray(frame).tobytes())
            if not quiet and (n - f0) % 120 == 0:
                el = time.time() - t0
                print(f"\r{n - f0}/{f1 - f0} frames  {(n - f0 + 1) / max(el, 1e-6):.1f} fps", end="", flush=True)
    finally:
        for s in open_src.values():
            s.close()
        enc.stdin.close()
        enc.wait()
    el = time.time() - t0
    print(f"\n{f1 - f0} frames in {el:.1f}s = {(f1 - f0) / el:.2f} fps")
    if enc.returncode:
        raise SystemExit(f"encoder failed ({enc.returncode})")
    os.remove(wav)
    return master, proxy


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="cmd", required=True)
    a = sp.add_parser("plan")
    a.add_argument("edl")
    a = sp.add_parser("render")
    a.add_argument("edl")
    a.add_argument("--proxy-only", action="store_true")
    a.add_argument("--from", dest="t_from", type=float, default=0.0)
    a.add_argument("--to", dest="t_to", type=float)
    a = sp.add_parser("stems")
    a.add_argument("edl")
    a.add_argument("--dir", help="default: next to the master, <id>-stems/")
    a = sp.add_parser("chapters")
    a.add_argument("edl", nargs="+")
    args = ap.parse_args()
    if args.cmd == "plan":
        plan(load(args.edl))
    elif args.cmd == "render":
        edl = load(args.edl)
        w = plan(edl)
        m, p = render(edl, args.proxy_only, args.t_from, args.t_to)
        print("master:", m if not args.proxy_only else "-")
        print("proxy: ", p)
    elif args.cmd == "stems":
        edl = load(args.edl)
        d = args.dir or os.path.join(os.path.dirname(expand(edl["output"]["master"], edl.get("vars", {}))), edl["id"] + "-stems")
        build_audio(edl, None, stems=d)
        print("stems:", d)
    elif args.cmd == "chapters":
        t = 0.0
        for e in args.edl:
            edl = load(e)
            ms = markers(edl) or [(0.0, edl.get("title", edl["id"]))]
            for mt, m in ms:
                tt = t + mt
                print(f"{int(tt // 60)}:{int(tt % 60):02d} {m}")
            t += edl["total"] / FPS
        print(f"total {mmss(t)}")


if __name__ == "__main__":
    main()
