#!/usr/bin/env python3
"""showcomp - compositing and graphics kit for the OpenQL showcase film.

2560x1440, 60 fps, ProRes 422 HQ (+ optional h264 proxy).  Pure Python 3 +
Pillow + numpy, with ffmpeg doing decode/encode.  No platform-specific APIs,
fonts and wordmark are loaded by path from ./assets.

Everything is a ``Clip``: an object with ``duration`` (seconds) and
``frame(t) -> uint8 array (1440, 2560, 3)``.  Devices (flicker, wipe, heat,
grid, loupe) combine clips; overlays (pill, footer, counter) wrap one clip and
draw on top; card / title are stand-alone graphics (optionally over a clip).
Anything that takes a clip also takes a file path (image -> slow Ken Burns,
video -> decoded through ffmpeg).

    from showcomp import *
    a, b = clip("off.png", 6), clip("on.png", 6)       # same Ken Burns -> aligned
    render(pill(flicker(a, b), [(0, "r_edgeChip 0"), (0.8, "r_edgeChip 1")]),
           "edgechip_flicker.mov", proxy="edgechip_flicker_proxy.mp4")

CLI: ``python3 showcomp.py --help`` (flicker, wipe, heat, grid, loupe, pill,
card, footer, counter, title, spec, snap).
"""
import argparse
import json
import math
import os
import subprocess
import sys
import time

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

# --------------------------------------------------------------------------
# constants
# --------------------------------------------------------------------------
W, H, FPS = 2560, 1440, 60
FR = 1.0 / FPS                      # one frame, seconds
M = 96                              # outer margin, px
LIME = (192, 255, 33)               # #c0ff21
OFFWHITE = (246, 247, 250)          # #f6f7fa
INK = (11, 11, 12)                  # #0b0b0c
HERE = os.path.dirname(os.path.abspath(__file__))
ASSETS = os.path.join(HERE, "assets")
FONT_REG = os.path.join(ASSETS, "Barlow-Regular.ttf")
FONT_BOLD = os.path.join(ASSETS, "Barlow-Bold.ttf")
IMAGE_EXT = {".png", ".jpg", ".jpeg", ".tif", ".tiff", ".webp", ".bmp"}


# --------------------------------------------------------------------------
# easing / interpolation
# --------------------------------------------------------------------------
def clamp(x, a=0.0, b=1.0):
    return a if x < a else b if x > b else x


def lerp(a, b, u):
    return a + (b - a) * u


def ease_io(x):                     # cubic in/out
    x = clamp(x)
    return 4 * x ** 3 if x < 0.5 else 1 - (-2 * x + 2) ** 3 / 2


def ease_out(x):                    # cubic out (arrivals)
    x = clamp(x)
    return 1 - (1 - x) ** 3


def ease_out5(x):                   # quintic out (snappier arrivals)
    x = clamp(x)
    return 1 - (1 - x) ** 5


def ease_in(x):
    x = clamp(x)
    return x ** 3


def seg(t, t0, dur):
    """progress 0..1 of an animation starting at t0 lasting dur seconds."""
    return clamp((t - t0) / dur) if dur > 0 else (1.0 if t >= t0 else 0.0)


def keys_at(keys, t, ease=ease_io):
    """keys = [(t, v0, v1, ...), ...] sorted by time; eased interpolation."""
    if t <= keys[0][0]:
        return np.array(keys[0][1:], dtype=float)
    for k0, k1 in zip(keys, keys[1:]):
        if t <= k1[0]:
            u = ease(seg(t, k0[0], k1[0] - k0[0]))
            return np.array(k0[1:], dtype=float) * (1 - u) + np.array(k1[1:], dtype=float) * u
    return np.array(keys[-1][1:], dtype=float)


def mix_c(c0, c1, u):
    return tuple(int(round(lerp(a, b, u))) for a, b in zip(c0, c1))


# --------------------------------------------------------------------------
# text and tile helpers  (tiles are PIL RGBA images / numpy (h,w,4) arrays)
# --------------------------------------------------------------------------
_fonts = {}


def font(bold, size):
    key = (bold, int(size))
    if key not in _fonts:
        _fonts[key] = ImageFont.truetype(FONT_BOLD if bold else FONT_REG, int(size))
    return _fonts[key]


def cap_h(f):
    b = f.getbbox("H", anchor="ls")
    return -b[1]


def text_w(s, f, tracking=0):
    if not s:
        return 0
    if tracking == 0:
        return f.getlength(s)
    return sum(f.getlength(c) + tracking for c in s) - tracking


def draw_text(d, x, cy, s, f, fill, tracking=0, anchor="l"):
    """Draw text with its CAP HEIGHT centred on cy.  anchor l / m / r on x."""
    w = text_w(s, f, tracking)
    if anchor == "m":
        x -= w / 2
    elif anchor == "r":
        x -= w
    base = cy + cap_h(f) / 2
    if tracking == 0:
        d.text((x, base), s, font=f, fill=fill, anchor="ls")
    else:
        for c in s:
            d.text((x, base), c, font=f, fill=fill, anchor="ls")
            x += f.getlength(c) + tracking
    return w


def with_alpha(c, a):
    return (c[0], c[1], c[2], int(clamp(a) * 255))


def tile(w, h, painter, ss=2):
    """Render a w x h RGBA tile; painter(draw, ss) draws in supersampled coords."""
    w, h = int(math.ceil(w)), int(math.ceil(h))
    im = Image.new("RGBA", (w * ss, h * ss), (255, 255, 255, 0))
    painter(ImageDraw.Draw(im), ss)
    return im.resize((w, h), Image.LANCZOS) if ss > 1 else im


def blit(dst, t, x, y, alpha=1.0, clip=None):
    """Alpha-composite RGBA tile `t` (PIL image or array) onto uint8 frame `dst`
    at integer (x, y).  `clip` = (x0, y0, x1, y1) restricts the drawn area."""
    if alpha <= 0.002:
        return
    if isinstance(t, Image.Image):
        t = np.asarray(t)
    h, w = t.shape[:2]
    x, y = int(round(x)), int(round(y))
    x0, y0, x1, y1 = max(x, 0), max(y, 0), min(x + w, W), min(y + h, H)
    if clip is not None:
        x0, y0 = max(x0, clip[0]), max(y0, clip[1])
        x1, y1 = min(x1, clip[2]), min(y1, clip[3])
    if x0 >= x1 or y0 >= y1:
        return
    s = t[y0 - y:y1 - y, x0 - x:x1 - x]
    a = s[..., 3:4].astype(np.float32) * (alpha / 255.0)
    reg = dst[y0:y1, x0:x1]
    reg[:] = (reg * (1.0 - a) + s[..., :3] * a + 0.5).astype(np.uint8)


def dim(frame, amount):
    """darken the frame in place by `amount` (0..1) towards black."""
    if amount <= 0:
        return
    k = int(round((1 - clamp(amount)) * 256))
    frame[:] = ((frame.astype(np.uint16) * k) >> 8).astype(np.uint8)


def rrect(d, box, r, fill=None, outline=None, width=1):
    d.rounded_rectangle(box, radius=r, fill=fill, outline=outline, width=width)


_bg_cache = {}


def backdrop(kind="dark"):
    """near-black broadcast background: soft light pool + vignette + 1 LSB dither
    (so 10-bit ProRes does not band).  Returns a new writable array."""
    if kind not in _bg_cache:
        yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
        cx, cy = 0.30 * W, 0.38 * H
        r = np.sqrt(((xx - cx) / W) ** 2 + ((yy - cy) / H) ** 2)
        glow = np.exp(-(r / 0.42) ** 2)
        vig = 1.0 - 0.35 * np.clip(np.sqrt(((xx - W / 2) / W) ** 2 + ((yy - H / 2) / H) ** 2) / 0.7, 0, 1) ** 2
        base = np.array(INK, np.float32)[None, None, :]
        tint = np.array([13, 16, 9], np.float32)[None, None, :]   # faint lime-black lift
        img = (base + tint * glow[..., None]) * vig[..., None]
        rng = np.random.default_rng(7)
        img += rng.uniform(-0.9, 0.9, (H, W, 1)).astype(np.float32)
        _bg_cache[kind] = np.clip(img + 0.5, 0, 255).astype(np.uint8)
    return _bg_cache[kind].copy()


# --------------------------------------------------------------------------
# clips
# --------------------------------------------------------------------------
class Clip:
    duration = 1.0
    fps = FPS

    def frame(self, t):             # -> writable uint8 (H, W, 3)
        raise NotImplementedError

    def frame_scaled(self, t, size):
        """frame resized to `size` (w, h) as a PIL image (cover-crop is the caller's job)."""
        return Image.fromarray(self.frame(t)).resize(size, Image.BICUBIC, reducing_gap=2.0)

    @property
    def n_frames(self):
        return max(1, int(round(self.duration * self.fps)))


class Solid(Clip):
    def __init__(self, color=INK, duration=1.0, gradient=False):
        self.color, self.duration, self.gradient = color, duration, gradient

    def frame(self, t):
        if self.gradient:
            return backdrop()
        return np.full((H, W, 3), self.color, np.uint8)


class KB:
    """Ken Burns: zoom (z0, z1), pan = focus centre ((x0,y0),(x1,y1)) normalised."""

    def __init__(self, zoom=(1.0, 1.06), pan=((0.5, 0.5), (0.515, 0.5))):
        self.zoom, self.pan = zoom, pan


class StillClip(Clip):
    def __init__(self, path, duration=6.0, kb="auto"):
        im = Image.open(path).convert("RGB")
        s = max(W / im.width, H / im.height)
        if abs(s - 1) > 1e-6:
            im = im.resize((int(round(im.width * s)), int(round(im.height * s))), Image.LANCZOS)
        l, tp = (im.width - W) // 2, (im.height - H) // 2
        self.img = im.crop((l, tp, l + W, tp + H)) if (im.width, im.height) != (W, H) else im
        self.duration = duration
        self.kb = KB() if kb in ("auto", True) else (None if kb in (None, False, "none") else kb)
        self.path = path

    def _box(self, t):
        u = ease_io(t / self.duration if self.duration > 0 else 0)
        z = lerp(self.kb.zoom[0], self.kb.zoom[1], u)
        cx = lerp(self.kb.pan[0][0], self.kb.pan[1][0], u) * W
        cy = lerp(self.kb.pan[0][1], self.kb.pan[1][1], u) * H
        bw, bh = W / z, H / z
        x0 = clamp(cx - bw / 2, 0, W - bw)
        y0 = clamp(cy - bh / 2, 0, H - bh)
        return (x0, y0, x0 + bw, y0 + bh)

    def frame(self, t):
        if self.kb is None:
            return np.array(self.img)
        return np.array(self.img.resize((W, H), Image.BICUBIC, box=self._box(t)))

    def frame_scaled(self, t, size):
        if self.kb is None:
            return self.img.resize(size, Image.BICUBIC, reducing_gap=2.0)
        return self.img.resize(size, Image.BICUBIC, box=self._box(t), reducing_gap=2.0)


class VideoClip(Clip):
    """Video decoded by ffmpeg (sequential reads; random access restarts it)."""

    def __init__(self, path, start=0.0, duration=None, fps=FPS, matrix="bt709"):
        self.path, self.start, self.fps, self.matrix = path, start, fps, matrix
        if duration is None:
            out = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration",
                                  "-of", "default=nw=1:nk=1", path], capture_output=True, text=True)
            duration = max(0.0, float(out.stdout.strip() or 0) - start)
        self.duration = duration
        self.proc, self.next_idx, self.last, self.eof = None, 0, None, False

    def _open(self, idx):
        self._close()
        vf = (f"fps={self.fps},scale={W}:{H}:flags=lanczos:force_original_aspect_ratio=increase:"
              f"in_color_matrix={self.matrix},crop={W}:{H}")
        cmd = ["ffmpeg", "-v", "error", "-ss", f"{self.start + idx / self.fps:.5f}", "-i", self.path,
               "-vf", vf, "-pix_fmt", "rgb24", "-f", "rawvideo", "-"]
        self.proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, bufsize=0)
        self.next_idx, self.eof = idx, False

    def _close(self):
        if self.proc is not None:
            try:
                self.proc.stdout.close()
                self.proc.kill()
                self.proc.wait()
            except Exception:
                pass
            self.proc = None

    def _read(self):
        buf = np.empty(H * W * 3, np.uint8)
        mv, got, n = memoryview(buf), 0, H * W * 3
        while got < n:
            r = self.proc.stdout.readinto(mv[got:])
            if not r:
                return None
            got += r
        return buf.reshape(H, W, 3)

    def frame(self, t):
        idx = int(round(t * self.fps))
        if self.proc is None or idx < self.next_idx or idx - self.next_idx > 90:
            self._open(idx)
        while self.next_idx <= idx and not self.eof:
            f = self._read()
            if f is None:
                self.eof = True
                break
            self.last, self.next_idx = f, self.next_idx + 1
        return (self.last if self.last is not None else np.zeros((H, W, 3), np.uint8)).copy()

    def __del__(self):
        self._close()


def clip(x, duration=None, kb="auto", **kw):
    """path / Clip -> Clip.  Images get Ken Burns (kb='none' to disable)."""
    if isinstance(x, Clip):
        return x
    ext = os.path.splitext(str(x))[1].lower()
    if ext in IMAGE_EXT:
        return StillClip(x, duration or 6.0, kb)
    return VideoClip(x, duration=duration, **kw)


class Wrap(Clip):
    """A clip plus overlay functions fn(frame, t) that draw in place."""

    def __init__(self, base, *overlays, duration=None):
        self.base, self.overlays = base, list(overlays)
        self.duration = duration if duration is not None else base.duration

    def frame(self, t):
        f = self.base.frame(t)
        for fn in self.overlays:
            fn(f, t)
        return f


def _as_wrap(c, duration=None):
    return c if isinstance(c, Wrap) else Wrap(c, duration=duration)


class Sequence(Clip):
    def __init__(self, clips, xfade=0.0):
        self.clips, self.xfade = list(clips), xfade
        self.starts, t = [], 0.0
        for c in self.clips:
            self.starts.append(t)
            t += c.duration - xfade
        self.duration = t + xfade

    def frame(self, t):
        t = min(t, self.duration - 1e-6)
        idx = max(i for i, s in enumerate(self.starts) if s <= t + 1e-9)
        c, s = self.clips[idx], self.starts[idx]
        f = c.frame(min(t - s, c.duration))
        if self.xfade > 0 and idx > 0 and t - s < self.xfade:
            p = self.clips[idx - 1]
            u = ease_io((t - s) / self.xfade)
            g = p.frame(min(t - self.starts[idx - 1], p.duration))
            f = (g.astype(np.float32) * (1 - u) + f.astype(np.float32) * u + 0.5).astype(np.uint8)
        return f


def sequence(clips, xfade=0.0):
    return Sequence(clips, xfade)


# --------------------------------------------------------------------------
# badges: ON/OFF tag, cvar pill (shared animated-text-pill machinery)
# --------------------------------------------------------------------------
def _style(on):
    if on:
        return dict(bg=(*LIME, 255), fg=INK, dot=INK, fill_dot=True)
    return dict(bg=(8, 8, 9, 168), fg=OFFWHITE, dot=OFFWHITE, fill_dot=False)


def badge_tile(old, new, p, size=1.0, glow=0.0):
    """ON/OFF badge morphing from state `old` to `new` ('ON'/'OFF'), p = 0..1."""
    f = font(True, 46 * size)
    h, padx, dot = 88 * size, 38 * size, 20 * size
    tr = 5 * size
    wo = padx * 2 + dot + 22 * size + text_w(old, f, tr)
    wn = padx * 2 + dot + 22 * size + text_w(new, f, tr)
    e = ease_io(p)
    wc = lerp(wo, wn, e)
    so, sn = _style(old == "ON"), _style(new == "ON")
    bg = mix_c(so["bg"], sn["bg"], e)
    fg = mix_c(so["fg"], sn["fg"], e)
    pad = 60 * size
    tw, th = wc + pad * 2, h + pad * 2
    dy = 26 * size

    def paint(d, ss):
        x0, y0 = pad * ss, pad * ss
        if glow > 0.01:
            g = Image.new("RGBA", (int(tw * ss), int(th * ss)), (0, 0, 0, 0))
            gd = ImageDraw.Draw(g)
            rrect(gd, (x0, y0, (pad + wc) * ss, (pad + h) * ss), h * ss / 2, fill=(*LIME, int(150 * glow)))
            g = g.filter(ImageFilter.GaussianBlur(16 * size * ss))
            d._image.alpha_composite(g)
        rrect(d, (x0, y0, (pad + wc) * ss, (pad + h) * ss), h * ss / 2, fill=bg,
              outline=(255, 255, 255, 34) if sn["bg"][3] < 255 else None, width=int(2 * ss))
        # dot
        cx, cy = (pad + padx + dot / 2) * ss, (pad + h / 2) * ss
        dcol = mix_c(so["dot"], sn["dot"], e)
        r = dot * ss / 2
        fillk = e if new == "ON" else 1 - e if old == "ON" else 0
        d.ellipse((cx - r, cy - r, cx + r, cy + r), outline=dcol, width=int(3.2 * ss))
        r2 = r * fillk
        if r2 > 0.5:
            d.ellipse((cx - r2, cy - r2, cx + r2, cy + r2), fill=dcol)
        # text, old slides out / new slides in (clipped to the pill)
        layer = Image.new("RGBA", (int(tw * ss), int(th * ss)), (0, 0, 0, 0))
        ld = ImageDraw.Draw(layer)
        tx = (pad + padx + dot + 22 * size) * ss
        ty = (pad + h / 2) * ss
        fs = font(True, 46 * size * ss)
        if old != new and p < 1:
            draw_text(ld, tx, ty - e * dy * ss, old, fs, (*so["fg"], int(255 * clamp(1 - e * 1.8))), tr * ss)
            draw_text(ld, tx, ty + (1 - e) * dy * ss, new, fs, (*sn["fg"], int(255 * e)), tr * ss)
        else:
            draw_text(ld, tx, ty, new, fs, (*fg, 255), tr * ss)
        mask = Image.new("L", layer.size, 0)
        rrect(ImageDraw.Draw(mask), (x0, y0, (pad + wc) * ss, (pad + h) * ss), h * ss / 2, fill=255)
        layer.putalpha(Image.fromarray(np.minimum(np.asarray(layer)[..., 3], np.asarray(mask))))
        d._image.alpha_composite(layer)

    return tile(tw, th, paint), pad


def flicker_tag_overlay(switch_times, states, anim=8 * FR, margin=M, pos="tl", size=1.0):
    """overlay fn: ON/OFF badge.  states[i] is the state ('ON'/'OFF') from
    switch_times[i] on (switch_times[0] == 0)."""
    cache = {}

    def fn(frame, t):
        i = max(k for k, s in enumerate(switch_times) if s <= t + 1e-9)
        new = states[i]
        # The text changes on the exact frame the picture does (no roll from the old
        # state: that lagged the cut by several frames); the switch is marked by a
        # short glow pulse after it instead.
        old = new
        p = 1.0
        key = (new, round(seg(t, switch_times[i], 12 * FR) * 12) if i > 0 else 12)
        if key not in cache:
            gl = 0.0
            if i > 0:
                gl = (1.0 if new == "ON" else 0.5) * (1.0 - seg(t, switch_times[i], 12 * FR))
            cache.clear()
            cache[key] = badge_tile(old, new, p, size, gl)
        tl, pad = cache[key]
        x = margin - pad
        y = margin - pad if pos == "tl" else H - margin - tl.height + pad
        enter = ease_out(seg(t, 0, 8 * FR))
        blit(frame, tl, x, y - (1 - enter) * 20, alpha=enter)

    return fn


# ---- cvar pill -----------------------------------------------------------
def _parse_cvar(spec):
    if spec is None:
        return None
    if isinstance(spec, (tuple, list)):
        return str(spec[0]), str(spec[1])
    name, _, val = str(spec).strip().partition(" ")
    return name, val.strip()


def cvar_pill_tile(name, v_old, v_new, p, flash, name_old=None):
    f = font(True, 44)
    h, padx, gap = 84, 36, 14
    e = ease_out5(p)
    nw = text_w(name, f)
    vo, vn = text_w(v_old, f), text_w(v_new, f)
    w = padx * 2 + nw + gap + lerp(vo, vn, e)
    pad = 46
    tw, th = w + pad * 2, h + pad * 2
    dy = 24

    def paint(d, ss):
        box = (pad * ss, pad * ss, (pad + w) * ss, (pad + h) * ss)
        if flash > 0.01:
            g = Image.new("RGBA", (int(tw * ss), int(th * ss)), (0, 0, 0, 0))
            rrect(ImageDraw.Draw(g), box, h * ss / 2, fill=(*LIME, int(170 * flash)))
            g = g.filter(ImageFilter.GaussianBlur(14 * ss))
            d._image.alpha_composite(g)
        rrect(d, box, h * ss / 2, fill=(8, 8, 9, 176),
              outline=(*mix_c((255, 255, 255), LIME, flash), int(36 + 200 * flash)), width=int((2 + 1.5 * flash) * ss))
        layer = Image.new("RGBA", (int(tw * ss), int(th * ss)), (0, 0, 0, 0))
        ld = ImageDraw.Draw(layer)
        fs = font(True, 44 * ss)
        cy = (pad + h / 2) * ss
        x = (pad + padx) * ss
        draw_text(ld, x, cy, name, fs, (*OFFWHITE, 255))
        vx = x + (nw + gap) * ss
        if v_old != v_new and p < 1:
            draw_text(ld, vx, cy - e * dy * ss, v_old, fs, (*LIME, int(255 * clamp(1 - e * 1.8))))
            draw_text(ld, vx, cy + (1 - e) * dy * ss, v_new, fs, (*LIME, int(255 * clamp((e - 0.45) * 1.8))))
        else:
            draw_text(ld, vx, cy, v_new, fs, (*LIME, 255))
        mask = Image.new("L", layer.size, 0)
        rrect(ImageDraw.Draw(mask), box, h * ss / 2, fill=255)
        layer.putalpha(Image.fromarray(np.minimum(np.asarray(layer)[..., 3], np.asarray(mask))))
        d._image.alpha_composite(layer)

    return tile(tw, th, paint), pad, h


def pill_overlay(text_by_time, anim=8 * FR, margin=M, lane_gap=18, y_offset=0):
    """cvar pill(s), bottom-left.  text_by_time: [(t, spec), ...] with spec =
    "name value" | (name, value) | None (hide) | [spec, ...] (stacked lanes).
    The pill appears at the first entry, rolls its value when it changes."""
    events = sorted(text_by_time, key=lambda e: e[0])
    lanes = {}
    for t, spec in events:
        specs = spec if isinstance(spec, list) else [spec]
        for li, s in enumerate(specs):
            lanes.setdefault(li, []).append((t, _parse_cvar(s)))
        for li in lanes:
            if li >= len(specs):
                lanes[li].append((t, None))
    caches = {li: {} for li in lanes}

    def fn(frame, t):
        ypos = H - margin - y_offset
        for li in sorted(lanes):
            evs = [e for e in lanes[li] if e[0] <= t + 1e-9]
            if not evs:
                continue
            ti, cur = evs[-1]
            prev = evs[-2][1] if len(evs) > 1 else None
            # find when the lane became visible / hidden
            if cur is None:                       # exit
                if prev is None:
                    continue
                q = seg(t, ti, 6 * FR)
                if q >= 1:
                    continue
                tl, pad, h = cvar_pill_tile(prev[0], prev[1], prev[1], 1.0, 0.0)
                ypos -= h + lane_gap
                blit(frame, tl, margin - pad - 30 * ease_in(q), ypos - pad, alpha=1 - ease_in(q))
                continue
            entering = prev is None
            if entering:
                p, flash = 1.0, 0.0
                tin = seg(t, ti, anim)
                old = cur
            else:
                # the new value is on screen on the switch frame itself; the flash
                # that follows marks the change (rolling the value in lagged the cut)
                p = 1.0
                flash = 1.0 - seg(t, ti, 16 * FR)
                old = cur
                tin = 1.0
            key = (cur, old, round(p * 60), round(flash * 60))
            c = caches[li]
            if key not in c:
                c.clear()
                c[key] = cvar_pill_tile(cur[0], old[1], cur[1], p, flash)
            tl, pad, h = c[key]
            ypos -= h + lane_gap
            e = ease_out5(tin)
            blit(frame, tl, margin - pad - (1 - e) * 44, ypos - pad, alpha=e)

    return fn


def pill(clip_, text_by_time, **kw):
    """cvar pill bottom-left over a clip: text_by_time = [(t, "name value"), ...]."""
    c = clip(clip_)
    return _wrap_add(c, pill_overlay(text_by_time, **kw), c.duration)


# --------------------------------------------------------------------------
# device 1: flicker
# --------------------------------------------------------------------------
class Flicker(Clip):
    def __init__(self, a, b, period=0.8, cycles=4, duration=None, labels=("OFF", "ON"), tag="tl"):
        self.a, self.b, self.period, self.cycles = a, b, period, cycles
        self.duration = duration if duration is not None else 2 * period * cycles
        self.labels = labels
        n = int(math.ceil(self.duration / period))
        times = [i * period for i in range(n)]
        states = [labels[i % 2] for i in range(n)]
        self.tag = flicker_tag_overlay(times, states, pos=tag) if tag else None

    def frame(self, t):
        k = int(t / self.period + 1e-9)
        f = (self.b if k % 2 else self.a).frame(t)
        if self.tag:
            self.tag(f, t)
        return f


def flicker(a, b, period=0.8, cycles=4, duration=None, kb="auto", **kw):
    """A/B alternation (A first = OFF, B = ON) every `period` s, `cycles` A+B
    pairs (duration = 2 * period * cycles) with an animated ON/OFF tag."""
    d = duration if duration is not None else 2 * period * cycles
    return Flicker(clip(a, d, kb), clip(b, d, kb), period, cycles, d, **kw)


# --------------------------------------------------------------------------
# device 2: wipe
# --------------------------------------------------------------------------
_XS = None


class Wipe(Clip):
    def __init__(self, a, b, keys=None, angle=0.0, duration=6.0, labels=("OFF", "ON"), glow=1.0):
        self.a, self.b, self.angle, self.duration, self.glow = a, b, angle, duration, glow
        d = duration
        self.keys = keys or [(0, 0.5), (0.7, 0.5), (0.7 + 0.30 * d, 0.14), (0.7 + 0.62 * d, 0.86),
                             (d - 0.5, 0.5)]
        self.labels = labels
        self.lab_cache = {}

    def _label(self, text):
        if text not in self.lab_cache:
            self.lab_cache[text] = badge_tile(text, text, 1.0, 0.62)
        return self.lab_cache[text]

    def frame(self, t):
        p = keys_at(self.keys, t)[0] * W
        ang = math.radians(self.angle)
        slope = math.tan(ang)
        ys = np.arange(H, dtype=np.float32)
        xl = p + (ys - H / 2) * slope                       # line x per row
        a, b = self.a.frame(t), self.b.frame(t)
        out = b
        xi = np.clip(np.floor(xl).astype(int), 0, W)
        for y in range(H):
            n = xi[y]
            if n > 0:
                out[y, :n] = a[y, :n]
        # line + glow, only in a band around it
        vis = ease_out(seg(t, 0, 10 * FR)) * (1 - ease_in(seg(t, self.duration - 8 * FR, 8 * FR)))
        if vis > 0.01:
            cosa = math.cos(ang)
            G = int(150 / cosa)
            cols = np.floor(xl).astype(int)[:, None] + np.arange(-G, G + 1)[None, :]
            valid = (cols >= 0) & (cols < W)
            colsc = np.clip(cols, 0, W - 1)
            rows = np.arange(H)[:, None]
            d = (cols + 0.5 - xl[:, None]) * cosa           # perpendicular distance, px
            ad = np.abs(d)
            core = np.clip(1.5 + 0.5 - ad, 0, 1)            # 3 px wide, antialiased
            gl = (0.70 * np.exp(-ad / 14) + 0.30 * np.exp(-ad / 55)) * self.glow
            reg = out[rows, colsc].astype(np.float32)
            reg = reg * (1 - gl[..., None] * vis) + np.array(LIME, np.float32) * gl[..., None] * vis
            reg = reg * (1 - core[..., None] * vis) + np.array([226, 255, 150], np.float32) * core[..., None] * vis
            reg = np.where(valid[..., None], reg, out[rows, colsc]).astype(np.uint8)
            out[rows, colsc] = reg
            # labels beside the line at label height
            ly = M
            xlab = p + (ly + 36 - H / 2) * slope
            for text, side in ((self.labels[0], -1), (self.labels[1], 1)):
                tl, pad = self._label(text)
                tw = tl.width - 2 * pad
                x = xlab - 34 - tw if side < 0 else xlab + 34
                room = (x - M) if side < 0 else (W - M - (x + tw))
                al = clamp(room / 80.0) * vis
                if al > 0:
                    blit(out, tl, x - pad, ly - pad, alpha=al)
        return out


def wipe(a, b, keys=None, angle=0.0, duration=6.0, kb="auto", **kw):
    """Lime divider crossing the frame; left = A (OFF), right = B (ON).
    keys = [(t, position 0..1), ...], eased; angle in degrees (try 4-8)."""
    return Wipe(clip(a, duration, kb), clip(b, duration, kb), keys, angle, duration, **kw)


# --------------------------------------------------------------------------
# device 3: heat
# --------------------------------------------------------------------------
def _heat_lut():
    v = np.linspace(0, 1, 256)
    stops_v = [0.0, 0.42, 1.0]
    stops_c = np.array([[34, 52, 8], list(LIME), [255, 255, 255]], float)
    rgb = np.stack([np.interp(v, stops_v, stops_c[:, i]) for i in range(3)], 1)
    alpha = np.clip(v / 0.16, 0, 1)
    alpha = alpha * alpha * (3 - 2 * alpha)
    return rgb.astype(np.float32), alpha.astype(np.float32)


class Heat(Clip):
    def __init__(self, a, b, gain=8.0, duration=4.0, blur=1.2, base="b", ramp=(0.35, 10 * FR),
                 legend=True, darken=0.58):
        self.a, self.b, self.gain, self.duration = a, b, gain, duration
        self.blur, self.base, self.ramp, self.darken = blur, base, ramp, darken
        self.lut_rgb, self.lut_a = _heat_lut()
        self.legend = legend
        self.leg_cache = {}

    def _gain(self, t):
        g = self.gain
        return float(keys_at(g, t)[0]) if isinstance(g, (list, tuple)) and g and isinstance(g[0], (list, tuple)) else float(g)

    def _legend(self, gain):
        gain = round(gain)
        key = gain
        if key in self.leg_cache:
            return self.leg_cache[key]
        w, h, pad = 700, 170, 40
        fb, fr = font(True, 34), font(False, 28)

        def paint(d, ss):
            rrect(d, (pad * ss, pad * ss, (pad + w) * ss, (pad + h) * ss), 22 * ss, fill=(8, 8, 9, 176),
                  outline=(255, 255, 255, 34), width=2 * ss)
            fbs, frs = font(True, 34 * ss), font(False, 28 * ss)
            draw_text(d, (pad + 34) * ss, (pad + 40) * ss, "\u0394  CHANGED PIXELS", fbs, (*OFFWHITE, 255), 3 * ss)
            draw_text(d, (pad + w - 34) * ss, (pad + 40) * ss, f"\u00d7{gain}", fbs, (*LIME, 255), 0, "r")
            bx0, bx1, by = (pad + 34) * ss, (pad + w - 34) * ss, (pad + 88) * ss
            n = bx1 - bx0
            lut, _ = self.lut_rgb, None
            grad = np.zeros((int(18 * ss), int(n), 4), np.uint8)
            xs = np.linspace(0, 1, int(n))
            for i in range(3):
                grad[..., i] = np.interp(xs, np.linspace(0, 1, 256), lut[:, i])[None, :]
            grad[..., 3] = 255
            gi = Image.fromarray(grad)
            m = Image.new("L", gi.size, 0)
            rrect(ImageDraw.Draw(m), (0, 0, gi.width - 1, gi.height - 1), 9 * ss, fill=255)
            gi.putalpha(m)
            d._image.alpha_composite(gi, (int(bx0), int(by)))
            draw_text(d, bx0, (pad + 138) * ss, "no change", frs, (*OFFWHITE, 170))
            draw_text(d, bx1, (pad + 138) * ss, "strong change", frs, (*OFFWHITE, 170), 0, "r")

        self.leg_cache[key] = (tile(w + 2 * pad, h + 2 * pad, paint), pad)
        return self.leg_cache[key]

    def _tables(self):
        if not hasattr(self, "_tab"):
            ink = INK
            k = 1.0 - self.darken
            grey = [[int(round(v * k + ink[c] * (1 - k))) for v in range(256)] for c in range(3)]
            rgb = np.clip(self.lut_rgb + 0.5, 0, 255).astype(int)
            self._tab = (grey, [rgb[:, c].tolist() for c in range(3)])
        return self._tab

    def frame(self, t):
        A = Image.fromarray(self.a.frame(t))
        B = Image.fromarray(self.b.frame(t))
        gain = self._gain(t)
        m = ease_io(seg(t, self.ramp[0], self.ramp[1]))
        grey_t, col_t = self._tables()
        base = B if self.base == "b" else A
        luma = base.convert("L")
        grey = Image.merge("RGB", [luma.point(grey_t[c]) for c in range(3)])   # desaturated, darkened
        if m < 1:
            grey = Image.blend(base, grey, m)
        if m > 0:
            dd = ImageChops.difference(A, B)
            r, g, bl = dd.split()
            d = ImageChops.lighter(ImageChops.lighter(r, g), bl)
            if self.blur:
                d = d.filter(ImageFilter.GaussianBlur(self.blur))
            idx = d.point([min(255, int(v * gain)) for v in range(256)])
            col = Image.merge("RGB", [idx.point(col_t[c]) for c in range(3)])
            amask = idx.point([int(a_ * m * 255 + 0.5) for a_ in self.lut_a])
            grey = Image.composite(col, grey, amask)
        out = np.array(grey)
        if self.legend:
            tl, pad = self._legend(gain)
            e = ease_out(seg(t, 0.2, 10 * FR))
            blit(out, tl, W - M - tl.width + pad, H - M - tl.height + pad + (1 - e) * 24, alpha=e)
        return out


def heat(a, b, gain=8.0, duration=4.0, kb="auto", **kw):
    """Where pixels changed: |A-B| amplified by `gain` (number or keyframes
    [(t, gain), ...]) mapped dark -> lime -> white over a grey, darkened frame."""
    return Heat(clip(a, duration, kb), clip(b, duration, kb), gain, duration, **kw)


# --------------------------------------------------------------------------
# device 4: grid
# --------------------------------------------------------------------------
def _label_tile(label, size=1.0):
    if isinstance(label, dict) and "kind" in label:          # three-state label (STOCK / OPENQL / OPENQL + x)
        return state_tag_tile(label["kind"], str(label.get("text", "")), 0.75 * size)
    f = font(True, 36 * size)
    if isinstance(label, (tuple, list)):
        name, val = str(label[0]), str(label[1])
    else:
        name, val = str(label), None
    h, padx, gap = 66 * size, 28 * size, 12 * size
    w = padx * 2 + text_w(name, f) + (gap + text_w(val, f) if val else 0)
    pad = 6

    def paint(d, ss):
        rrect(d, (pad * ss, pad * ss, (pad + w) * ss, (pad + h) * ss), h * ss / 2, fill=(8, 8, 9, 184),
              outline=(255, 255, 255, 34), width=2 * ss)
        fs = font(True, 36 * size * ss)
        x = draw_text(d, (pad + padx) * ss, (pad + h / 2) * ss, name, fs, (*OFFWHITE, 255))
        if val:
            draw_text(d, (pad + padx) * ss + x + gap * ss, (pad + h / 2) * ss, val, fs, (*LIME, 255))

    return tile(w + 2 * pad, h + 2 * pad, paint), pad


class Grid(Clip):
    def __init__(self, clips, labels=None, cols=2, gap=6, duration=None, highlight=None, intro=True):
        self.clips, self.cols, self.gap, self.intro = clips, cols, gap, intro
        self.labels = labels or [None] * len(clips)
        self.highlight = highlight
        self.duration = duration or max(c.duration for c in clips)
        n = len(clips)
        self.rows = int(math.ceil(n / cols))
        self.tw = (W - gap * (cols - 1)) // cols
        self.th = (H - gap * (self.rows - 1)) // self.rows
        self.lab = [(_label_tile(l) if l is not None else None) for l in self.labels]

    def frame(self, t):
        out = np.full((H, W, 3), INK, np.uint8)
        # tile aspect may differ from 16:9 -> cover crop
        asp = self.tw / self.th
        if W / H > asp:
            cw, ch = int(round(H * asp)), H
        else:
            cw, ch = W, int(round(W / asp))
        for i, c in enumerate(self.clips):
            r, k = divmod(i, self.cols)
            x, y = k * (self.tw + self.gap), r * (self.th + self.gap)
            u = ease_out(seg(t, 0.05 + i * 4 * FR, 12 * FR)) if self.intro else 1.0
            if u <= 0:
                continue
            if abs(asp - W / H) / (W / H) < 0.02:
                im = c.frame_scaled(min(t, c.duration), (self.tw, self.th))
            else:
                im = Image.fromarray(c.frame(min(t, c.duration)))
                l, tp = (W - cw) // 2, (H - ch) // 2
                im = im.crop((l, tp, l + cw, tp + ch)).resize((self.tw, self.th), Image.BICUBIC, reducing_gap=2.0)
            a = np.asarray(im)
            if u < 1:
                a = (a.astype(np.float32) * u + 0.5).astype(np.uint8)
            out[y:y + self.th, x:x + self.tw] = a
            if self.highlight == i:
                bw = 5
                out[y:y + bw, x:x + self.tw] = LIME
                out[y + self.th - bw:y + self.th, x:x + self.tw] = LIME
                out[y:y + self.th, x:x + bw] = LIME
                out[y:y + self.th, x + self.tw - bw:x + self.tw] = LIME
            if self.lab[i] is not None:
                tl, pad = self.lab[i]
                e = ease_out(seg(t, 0.25 + i * 4 * FR, 8 * FR))
                blit(out, tl, x + 36 - pad, y + self.th - 36 - tl.height + pad + (1 - e) * 14, alpha=e)
        return out


def grid(clips, labels=None, cols=2, gap=6, duration=None, kb="auto", **kw):
    d = duration or 5.0
    return Grid([clip(c, d, kb) for c in clips], labels, cols, gap, d, **kw)


# --------------------------------------------------------------------------
# device 5: loupe
# --------------------------------------------------------------------------
class Loupe(Clip):
    """Circular magnifier with a lime ring.  center / radius in output pixels.
    keyframes = [(t, cx, cy, radius, zoom), ...] (eased).  mode 'lens' draws
    the magnifier on the detail; mode 'inset' draws a ring on the detail and
    the magnified bubble elsewhere (`place` = (x, y) of its centre)."""

    def __init__(self, base, center=(1280, 720), radius=260, zoom=4.0, keyframes=None,
                 duration=None, mode="lens", place=None, intro=8 * FR):
        self.base = base
        self.duration = duration if duration is not None else base.duration
        self.keys = keyframes or [(0, center[0], center[1], radius, zoom)]
        self.mode, self.place, self.intro = mode, place, intro
        self.tag_cache = {}

    def _bubble(self, src, cx, cy, r, z, grow, t):
        D = int(round(2 * r))
        half = r / z
        sx = clamp(cx, half, W - half)
        sy = clamp(cy, half, H - half)
        lens = Image.fromarray(src).resize((D, D), Image.LANCZOS, box=(sx - half, sy - half, sx + half, sy + half))
        pad = 70
        T = D + 2 * pad
        ss = 3
        # circle mask, antialiased by supersampling
        mk = Image.new("L", (D * ss, D * ss), 0)
        ImageDraw.Draw(mk).ellipse((0, 0, D * ss - 1, D * ss - 1), fill=255)
        mk = mk.resize((D, D), Image.LANCZOS)
        layer = Image.new("RGBA", (T, T), (0, 0, 0, 0))
        # shadow + glow
        sh = Image.new("RGBA", (T, T), (0, 0, 0, 0))
        ImageDraw.Draw(sh).ellipse((pad - 4, pad + 8, pad + D + 4, pad + D + 16), fill=(0, 0, 0, 150))
        layer.alpha_composite(sh.filter(ImageFilter.GaussianBlur(20)))
        gl = Image.new("RGBA", (T, T), (0, 0, 0, 0))
        ImageDraw.Draw(gl).ellipse((pad - 6, pad - 6, pad + D + 6, pad + D + 6), outline=(*LIME, 190), width=10)
        layer.alpha_composite(gl.filter(ImageFilter.GaussianBlur(14)))
        lens = lens.convert("RGBA")
        lens.putalpha(mk)
        layer.alpha_composite(lens, (pad, pad))
        ring = Image.new("RGBA", (T * ss, T * ss), (0, 0, 0, 0))
        rd = ImageDraw.Draw(ring)
        o, w = pad * ss - 3 * ss, 6 * ss
        rd.ellipse((o, o, (pad + D) * ss + 3 * ss, (pad + D) * ss + 3 * ss), outline=(*LIME, 255), width=w)
        layer.alpha_composite(ring.resize((T, T), Image.LANCZOS))
        # zoom tag
        txt = f"{z:.1f}\u00d7".replace(".0\u00d7", "\u00d7")
        if txt not in self.tag_cache:
            self.tag_cache[txt] = _zoom_tag(txt)
        tg, tpad = self.tag_cache[txt]
        ang = math.radians(40)
        tx = pad + D / 2 + (r + 2) * math.cos(ang) - tg.width / 2 + tpad
        ty = pad + D / 2 + (r + 2) * math.sin(ang) - tg.height / 2 + tpad
        layer.alpha_composite(tg, (int(tx - tpad), int(ty - tpad)))
        return layer, pad

    def frame(self, t):
        f = self.base.frame(t)
        cx, cy, r, z = keys_at(self.keys, t)
        grow = ease_out5(seg(t, 0, self.intro)) * (1 - ease_in(seg(t, self.duration - self.intro, self.intro)))
        if grow <= 0.01:
            return f
        rr = r * (0.55 + 0.45 * grow)
        src = f
        if self.mode == "inset":
            px, py = self.place or self._auto_place(cx, cy, r)
            half = r / z
            ring = Image.new("RGBA", (int(2 * half + 40), int(2 * half + 40)), (0, 0, 0, 0))
            lay, pad = self._bubble(src, cx, cy, rr, z, grow, t)
            # target ring on the detail + connector line
            ov = Image.new("RGBA", (W, H), (0, 0, 0, 0)) if False else None
            self._target(f, cx, cy, half, (px, py), rr, grow)
            blit(f, lay, px - rr - pad, py - rr - pad, alpha=grow)
        else:
            lay, pad = self._bubble(src, cx, cy, rr, z, grow, t)
            blit(f, lay, cx - rr - pad, cy - rr - pad, alpha=grow)
        return f

    def _auto_place(self, cx, cy, r):
        cands = [(W - M - r, M + r), (M + r, M + r), (W - M - r, H - M - r)]
        return max(cands, key=lambda c: (c[0] - cx) ** 2 + (c[1] - cy) ** 2)

    def _target(self, f, cx, cy, half, place, rr, grow):
        x0, y0 = int(cx - half - 12), int(cy - half - 12)
        n = int(2 * half + 24)
        ss = 3
        tl = Image.new("RGBA", (n * ss, n * ss), (0, 0, 0, 0))
        ImageDraw.Draw(tl).ellipse((12 * ss, 12 * ss, (n - 12) * ss, (n - 12) * ss), outline=(*LIME, 255), width=4 * ss)
        blit(f, tl.resize((n, n), Image.LANCZOS), x0, y0, alpha=grow)
        # connector between the two rings (clipped outside both circles)
        px, py = place
        dx, dy = px - cx, py - cy
        L = math.hypot(dx, dy)
        if L > half + rr + 20:
            ux, uy = dx / L, dy / L
            ax, ay = cx + ux * (half + 6), cy + uy * (half + 6)
            bx, by = px - ux * (rr + 6), py - uy * (rr + 6)
            x1, y1 = int(min(ax, bx)) - 4, int(min(ay, by)) - 4
            x2, y2 = int(max(ax, bx)) + 4, int(max(ay, by)) + 4
            wd, ht = x2 - x1, y2 - y1
            ln = Image.new("RGBA", (wd * 2, ht * 2), (0, 0, 0, 0))
            ImageDraw.Draw(ln).line(((ax - x1) * 2, (ay - y1) * 2, (bx - x1) * 2, (by - y1) * 2), fill=(*LIME, 200), width=4)
            blit(f, ln.resize((wd, ht), Image.LANCZOS), x1, y1, alpha=grow * 0.9)


def _zoom_tag(txt):
    fnt = font(True, 40)
    w, h, pad = text_w(txt, fnt) + 48, 62, 6

    def paint(d, ss):
        rrect(d, (pad * ss, pad * ss, (pad + w) * ss, (pad + h) * ss), h * ss / 2, fill=(*LIME, 255))
        draw_text(d, (pad + w / 2) * ss, (pad + h / 2) * ss, txt, font(True, 40 * ss), (*INK, 255), 0, "m")

    return tile(w + 2 * pad, h + 2 * pad, paint), pad


def loupe(clip_, center=(1280, 720), radius=260, zoom=4.0, keyframes=None, duration=None,
          kb="auto", **kw):
    """Magnifier on a clip.  `keyframes` [(t, cx, cy, radius, zoom), ...] moves/zooms it."""
    c = clip(clip_, duration, kb)
    return Loupe(c, center, radius, zoom, keyframes, duration, **kw)


# --------------------------------------------------------------------------
# footer, counter (overlays on a clip, or on the dark backdrop)
# --------------------------------------------------------------------------
def _footer_tile(segments, t_prog):
    fl, fv, fn_ = font(True, 26), font(True, 46), font(False, 30)
    h, padx = 124, 48
    inner = W - 2 * M
    nat = []
    for lab, val, note, kind in segments:
        w = max(text_w(lab, fl, 5) + (44 if kind else 0), text_w(val, fv) + (44 if kind else 0) + (text_w(note, fn_) + 20 if note else 0))
        nat.append(w)
    free = inner - 2 * padx - sum(nat)
    gap = free / max(1, len(segments) - 1) if len(segments) > 1 else 0
    pad = 20

    def paint(d, ss):
        rrect(d, (pad * ss, pad * ss, (pad + inner) * ss, (pad + h) * ss), 24 * ss, fill=(8, 8, 9, 196),
              outline=(255, 255, 255, 34), width=2 * ss)
        x = pad + padx
        fls, fvs, fns = font(True, 26 * ss), font(True, 46 * ss), font(False, 30 * ss)
        for i, ((lab, val, note, kind), w) in enumerate(zip(segments, nat)):
            if i > 0:
                sx = (x - gap / 2) * ss
                d.line((sx, (pad + 26) * ss, sx, (pad + h - 26) * ss), fill=(255, 255, 255, 40), width=2 * ss)
            vx = x
            if kind:                       # live = filled dot, latched = ring
                cx, cy, r = (x + 12) * ss, (pad + h / 2 + 14) * ss, 11 * ss
                if kind == "live":
                    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(*LIME, 255))
                else:
                    d.ellipse((cx - r, cy - r, cx + r, cy + r), outline=(*LIME, 255), width=int(3.4 * ss))
                vx = x + 44
            draw_text(d, x * ss, (pad + 36) * ss, lab, fls, (*LIME, 255), 5 * ss)
            vw = draw_text(d, vx * ss, (pad + 80) * ss, val, fvs, (*OFFWHITE, 255))
            if note:
                draw_text(d, vx * ss + vw + 20 * ss, (pad + 82) * ss, note, fns, (*OFFWHITE, 150))
            x += w + gap

    return tile(inner + 2 * pad, h + 2 * pad, paint), pad, h


def footer_overlay(segments, t0=0.2, hold=None, duration=2.0):
    tl, pad, h = _footer_tile(segments, 1.0)

    def fn(frame, t):
        a = ease_out5(seg(t, t0, 12 * FR)) * (1 - ease_in(seg(t, duration - 8 * FR, 8 * FR)))
        if a <= 0.002:
            return
        y = H - M - h - pad + (1 - ease_out5(seg(t, t0, 12 * FR))) * 44 + ease_in(seg(t, duration - 8 * FR, 8 * FR)) * 30
        # soft shade so the bar reads on bright footage
        k = int(a * 90)
        band = frame[H - 330:]
        grad = (np.linspace(0, 1, band.shape[0], dtype=np.float32) ** 1.6)[:, None, None] * (k / 255.0)
        band[:] = (band * (1 - grad)).astype(np.uint8)
        blit(frame, tl, M - pad, y, alpha=a)
        # lime hairline sweeping along the top of the bar
        lw = int((W - 2 * M) * ease_out(seg(t, t0 + 4 * FR, 18 * FR)))
        yy = int(y + pad)
        if lw > 0 and yy + 3 < H:
            reg = frame[yy:yy + 3, M:M + lw]
            reg[:] = (reg * (1 - a) + np.array(LIME, np.float32) * a).astype(np.uint8)

    return fn


def footer(clip_=None, cost="0.42 ms/frame", default="off", mode="latched", note="Titan RTX \u00b7 1440p",
           segments=None, duration=2.0, t0=0.2):
    """One-line bottom bar: COST \u00b7 DEFAULT \u00b7 LATCHED/LIVE.  Without a clip it is
    drawn on the dark backdrop for `duration` seconds."""
    if segments is None:
        m = str(mode).lower()
        segments = [("COST", cost, note, None),
                    ("DEFAULT", default, None, None),
                    ("APPLIES", "live" if m == "live" else "latched" if m == "latched" else m,
                     "changes on the spot" if m == "live" else "needs vid_restart" if m == "latched" else None,
                     "live" if m == "live" else "latched")]
    base = clip(clip_, duration) if clip_ is not None else Solid(gradient=True, duration=duration)
    d = base.duration
    return _wrap_add(base, footer_overlay(segments, t0, duration=d), d)


def _wrap_add(base, fn, d):
    if isinstance(base, Wrap):
        return Wrap(base.base, *base.overlays, fn, duration=d)
    return Wrap(base, fn, duration=d)


def counter(clip_=None, start=0, end=171, label="", sub="", prefix="", suffix="", decimals=0,
            t0=0.3, dur=1.6, duration=None, pos="center", size=420, fmt=None, dim_=0.55, scrim=0.0):
    """Big animated number start -> end (ease-out), cells fixed so digits do not
    jitter; turns lime when it lands.  Over a clip (dimmed) or the dark backdrop."""
    base = clip(clip_, duration or 4.0) if clip_ is not None else Solid(gradient=True, duration=duration or 3.5)
    d = base.duration
    over = clip_ is not None
    f = font(True, size)
    fl = font(True, 44)
    fs_ = font(False, 46)
    cell = max(f.getlength(c) for c in "0123456789")
    fin = fmt(end) if fmt else f"{end:,.{decimals}f}"

    def layout(s):
        return [(c, cell if c.isdigit() else f.getlength(c)) for c in s]

    total = sum(w for _, w in layout(prefix + fin + suffix))
    cx, cy = (W / 2, H / 2 - 40) if pos == "center" else pos
    sub_tiles = {}
    scrim_tile = None
    if scrim > 0:
        # soft dark ellipse behind a corner counter, so it reads over a bright, undimmed clip
        sw_, sh_ = int(total + size * 1.6), int(size * 2.6)
        yy, xx = np.mgrid[0:sh_, 0:sw_]
        r2 = ((xx - sw_ / 2) / (sw_ / 2)) ** 2 + ((yy - sh_ / 2) / (sh_ / 2)) ** 2
        al = np.clip(1 - r2, 0, 1) ** 1.6 * 255 * scrim
        scrim_tile = np.zeros((sh_, sw_, 4), np.uint8)
        scrim_tile[..., 3] = al.astype(np.uint8)

    def fn(frame, t):
        a_in = ease_out(seg(t, 0, 10 * FR))
        a_out = 1 - ease_in(seg(t, d - 8 * FR, 8 * FR))
        a = a_in * a_out
        if a <= 0.002:
            return
        if over and dim_ > 0:
            dim(frame, dim_ * a)
        if scrim_tile is not None:
            blit(frame, scrim_tile, cx - scrim_tile.shape[1] / 2, cy + size * 0.25 - scrim_tile.shape[0] / 2, alpha=a)
        u = ease_out5(seg(t, t0, dur))
        v = lerp(start, end, u)
        s = (fmt(v) if fmt else f"{v:,.{decimals}f}")
        full = prefix + s + suffix
        done = seg(t, t0 + dur, 12 * FR)
        col = mix_c(OFFWHITE, LIME, ease_io(done))
        scale = 1.0 + 0.035 * math.sin(math.pi * clamp(seg(t, t0 + dur, 16 * FR)))
        pw, ph = int(total + 80), int(size * 1.1)
        lay = Image.new("RGBA", (pw, ph), (0, 0, 0, 0))
        ld = ImageDraw.Draw(lay)
        x = pw - 40 - total + (total - sum(w for _, w in layout(full)))
        # right-align inside the final width so the number grows to the left
        x = 40 + total - sum(w for _, w in layout(full))
        for ch, w in layout(full):
            ld.text((x + (w - f.getlength(ch)) / 2 if ch.isdigit() else x, ph * 0.82), ch, font=f, fill=(*col, 255), anchor="ls")
            x += w
        if scale != 1.0:
            lay = lay.resize((int(pw * scale), int(ph * scale)), Image.LANCZOS)
        yo = (1 - a_in) * 30
        blit(frame, lay, cx - lay.width / 2, cy - lay.height / 2 + yo, alpha=a)
        # label + sub
        if label:
            key = ("l", label)
            if key not in sub_tiles:
                lw = text_w(label.upper(), fl, 8) + 20
                sub_tiles[key] = tile(lw, 70, lambda d_, ss: draw_text(d_, 10 * ss, 35 * ss, label.upper(), font(True, 44 * ss), (*LIME, 255), 8 * ss))
            tl = sub_tiles[key]
            e = ease_out(seg(t, t0 + 0.15, 12 * FR))
            blit(frame, tl, cx - tl.width / 2, cy + size * 0.42 + 24 + (1 - e) * 20, alpha=e * a_out)
        if sub:
            key = ("s", sub)
            if key not in sub_tiles:
                sw = text_w(sub, fs_) + 20
                sub_tiles[key] = tile(sw, 70, lambda d_, ss: draw_text(d_, 10 * ss, 35 * ss, sub, font(False, 46 * ss), (*OFFWHITE, 190)))
            tl = sub_tiles[key]
            e = ease_out(seg(t, t0 + 0.3, 12 * FR))
            blit(frame, tl, cx - tl.width / 2, cy + size * 0.42 + 102 + (1 - e) * 20, alpha=e * a_out)

    return _wrap_add(base, fn, d)


# --------------------------------------------------------------------------
# card (chapter card) and title
# --------------------------------------------------------------------------
def _letter(txt, f, fill, tracking=0, pad=8):
    w, h = text_w(txt, f, tracking) + pad * 2, f.size * 1.35
    return tile(w, h, lambda d, ss: draw_text(d, pad * ss, h * ss / 2, txt, font(f.path == FONT_BOLD, f.size * ss), fill, tracking * ss)), pad


def _chip(txt, outline=LIME, fg=LIME, fill=None, h=72, size=40):
    f = font(True, size)
    w, pad = text_w(txt, f) + 52, 6

    def paint(d, ss):
        rrect(d, (pad * ss, pad * ss, (pad + w) * ss, (pad + h) * ss), h * ss / 2,
              fill=fill, outline=(*outline, 255), width=int(3 * ss))
        draw_text(d, (pad + w / 2) * ss, (pad + h / 2) * ss, txt, font(True, size * ss), (*fg, 255), 0, "m")

    return tile(w + 2 * pad, h + 2 * pad, paint), pad


class Card(Clip):
    def __init__(self, pr, title, stats="", deps=(), cvars=(), note="", duration=3.0, bg=None, label="PULL REQUEST"):
        self.duration = duration
        self.bg = clip(bg, duration) if bg is not None else None
        self.els = []                              # (tile, pad, x, y, t_start, kind)
        X = 160
        # -- static tiles
        self.bar = None
        fL = font(True, 30)
        lab = _letter(label, fL, (*LIME, 255), 7)
        self.add(lab, X, 150, 0.10, "up")
        num_f = font(True, 540)
        num = f"#{pr}"
        nt = tile(text_w(num, num_f) + 60, 600, lambda d, ss: d.text((30 * ss, 540 * ss), num, font=font(True, 540 * ss), fill=(*LIME, 255), anchor="ls"), ss=1)
        self.add((nt, 0), X - 55, 150, 0.18, "numrise")
        # title (auto-fit, wrap to 2 lines)
        tsz, lines = 132, [title]
        while text_w(title, font(True, tsz)) > 1330 and tsz > 84:
            tsz -= 4
        if text_w(title, font(True, tsz)) > 1330:
            words, lines, cur = title.split(), [], ""
            for w_ in words:
                if text_w((cur + " " + w_).strip(), font(True, tsz)) > 1330 and cur:
                    lines.append(cur)
                    cur = w_
                else:
                    cur = (cur + " " + w_).strip()
            lines.append(cur)
        y = 770
        for i, ln in enumerate(lines):
            tt = _letter(ln, font(True, tsz), (*OFFWHITE, 255), 0)
            self.add(tt, X - 8, y + i * tsz * 1.12, 0.30 + i * 0.07, "reveal", reveal_h=tsz * 1.35)
        y += len(lines) * tsz * 1.12 + 20
        if stats:
            st = _letter(stats, font(False, 50), (*OFFWHITE, 200), 1)
            self.add(st, X - 8, y, 0.46, "up")
            y += 86
        if note:
            nt_ = _letter(note, font(False, 40), (*LIME, 230), 0)
            self.add(nt_, X - 8, y, 0.54, "up")
            y += 70
        # chips
        cy_ = max(y + 10, 1150) if False else y + 12
        dl = _letter("depends on" if deps else "stands alone", font(False, 40), (*OFFWHITE, 150), 1)
        self.add(dl, X - 8, cy_ + 12, 0.58, "up")
        cx_ = X + text_w("depends on" if deps else "stands alone", font(False, 40)) + 36
        for i, dpn in enumerate(deps):
            ch, cp = _chip(f"#{dpn}")
            self.add((ch, cp), cx_ - cp, cy_ - cp, 0.62 + i * 0.07, "pop")
            cx_ += ch.width - 2 * cp + 18
        # cvars column
        if cvars:
            CX = 1640
            hd = _letter("CVARS", fL, (*LIME, 255), 7)
            self.add(hd, CX, 150, 0.22, "slide")
            step = min(78, 840 / max(1, len(cvars)))
            fcv = font(True, 46 if step > 62 else 38)
            for i, cv in enumerate(cvars):
                cv_t = _letter(str(cv), fcv, (*OFFWHITE, 255), 0)
                self.add(cv_t, CX, 238 + i * step, 0.30 + i * 0.05, "slide")
                self.add((tile(W - M - CX, 4, lambda d, ss: d.line((0, 2 * ss, (W - M - CX) * ss, 2 * ss), fill=(255, 255, 255, 30), width=2 * ss), 1), 0),
                         CX, 238 + i * step + 30 + step * 0.5, 0.30 + i * 0.05, "fade")
        self.vline = (X - 60, 150, 1290)
        self.base_bg = backdrop() if self.bg is None else None

    def add(self, tp, x, y, t0, kind, reveal_h=None):
        tl, pad = tp
        self.els.append((tl, pad, x - pad, y, t0, kind, reveal_h))

    def frame(self, t):
        d = self.duration
        out_p = ease_in(seg(t, d - 10 * FR, 10 * FR))
        in_p = ease_out(seg(t, 0, 8 * FR))
        if self.bg is not None:
            f = self.bg.frame(min(t, self.bg.duration))
            dim(f, 0.86 * in_p)
        else:
            f = self.base_bg.copy()
        ga = 1 - out_p
        # lime vertical rule draws down
        x, y0, y1 = self.vline
        hh = int((y1 - y0) * ease_out5(seg(t, 0.0, 16 * FR)) * (1 - out_p))
        if hh > 0:
            f[y0 + int((y1 - y0) * out_p * 0):y0 + hh, x:x + 5] = LIME
        for tl, pad, x, y, t0, kind, rh in self.els:
            p = seg(t, t0, 12 * FR)
            if p <= 0:
                continue
            e = ease_out5(p)
            ox = oy = 0.0
            al = e
            clipr = None
            if kind == "up":
                oy = (1 - e) * 26
            elif kind == "numrise":
                oy = (1 - e) * 70
            elif kind == "reveal":
                oy = (1 - e) * rh * 0.9
                clipr = (0, int(y + 4), W, int(y + rh))
                al = clamp(p * 3)
            elif kind == "slide":
                ox = (1 - e) * 50
            elif kind == "pop":
                oy = (1 - e) * 14
            oy -= out_p * 34 * (0.5 if kind == "fade" else 1)
            blit(f, tl, x + ox, y + oy, alpha=al * ga, clip=clipr)
        return f


def card(pr=9, title="Edge chips", stats="+9,477 lines \u00b7 1 file", deps=(5, 6), cvars=(),
         note="", duration=3.0, bg=None, **kw):
    """Chapter card (3 s): PR number, title, stats, `depends on` chips, cvar list."""
    return Card(pr, title, stats, tuple(deps), tuple(cvars), note, duration, bg, **kw)


class Title(Clip):
    def __init__(self, subtitle="", duration=5.0, bg=None, width=1560):
        self.duration, self.subtitle = duration, subtitle
        self.bg = clip(bg, duration) if bg is not None else None
        p = os.path.join(ASSETS, "overtake_4096.png")
        if not os.path.exists(p):
            p = os.path.join(ASSETS, "overtake.png")
        im = Image.open(p).convert("RGBA")
        im = im.crop(im.split()[3].getbbox())
        self.wm = im.resize((width, int(round(im.height * width / im.width))), Image.LANCZOS)
        fs = font(False, 54)
        self.sub_t, self.sub_pad = _letter(subtitle, fs, (*OFFWHITE, 215), 3, pad=10) if subtitle else (None, 0), 0
        if subtitle:
            self.sub_t, self.sub_pad = _letter(subtitle, fs, (*OFFWHITE, 215), 3, pad=10)
        self.base_bg = backdrop() if self.bg is None else None

    def frame(self, t):
        d = self.duration
        out_p = ease_in(seg(t, d - 10 * FR, 10 * FR))
        if self.bg is not None:
            f = self.bg.frame(min(t, self.bg.duration))
            dim(f, 0.8 * ease_out(seg(t, 0, 8 * FR)))
        else:
            f = self.base_bg.copy()
        wm = self.wm
        tot_h = wm.height + 150
        y = (H - tot_h) / 2
        x = (W - wm.width) / 2
        # wordmark: italic-slanted wipe reveal, left -> right, with a lime leading edge
        p = ease_out5(seg(t, 0.15, 22 * FR))
        if p > 0:
            lay = wm.copy()
            m = Image.new("L", lay.size, 0)
            slant = wm.height * 0.30
            edge = -slant + (lay.width + slant * 2) * p
            ImageDraw.Draw(m).polygon([(0, 0), (edge + slant, 0), (edge, lay.height), (0, lay.height)], fill=255)
            a = np.minimum(np.asarray(lay)[..., 3], np.asarray(m))
            lay.putalpha(Image.fromarray(a))
            sc = 1.0 + 0.03 * (1 - p)
            if sc != 1.0:
                lay = lay.resize((int(lay.width * sc), int(lay.height * sc)), Image.LANCZOS)
            ox = (lay.width - wm.width) / 2
            oy = (lay.height - wm.height) / 2
            blit(f, lay, x - ox, y - oy, alpha=1 - out_p)
            if p < 1:                       # lime leading edge
                ex = x + edge + slant * 0.5
                band = Image.new("RGBA", (10, wm.height), (*LIME, 255))
                sh = Image.new("RGBA", (int(slant) + 10, wm.height), (0, 0, 0, 0))
                ImageDraw.Draw(sh).polygon([(slant, 0), (slant + 8, 0), (8, wm.height), (0, wm.height)], fill=(*LIME, 255))
                blit(f, sh, ex - slant / 2 + slant * 0.5 - 4, y, alpha=(1 - p) * 0.9 * (1 - out_p))
        # subtitle + line
        if self.sub_t is not None:
            e = ease_out(seg(t, 0.85, 14 * FR))
            ly = y + wm.height + 80
            lw = int(min(wm.width, 280 + 0) * ease_out5(seg(t, 0.75, 24 * FR)))
            if lw > 0:
                xx = int(W / 2 - lw / 2)
                f[int(ly):int(ly) + 4, xx:xx + lw] = (np.array(LIME, np.float32) * (1 - out_p) + f[int(ly):int(ly) + 4, xx:xx + lw].astype(np.float32) * out_p).astype(np.uint8)
            blit(f, self.sub_t, W / 2 - self.sub_t.width / 2, ly + 56 + (1 - e) * 22, alpha=e * (1 - out_p))
        return f


def title(subtitle="14 pull requests \u00b7 ~82,000 lines of code \u00b7 one frame at a time", duration=5.0, bg=None, **kw):
    """OpenQL wordmark + subtitle animated in (wordmark wipes in along its own slant)."""
    return Title(subtitle, duration, bg, **kw)


# --------------------------------------------------------------------------
# rendering
# --------------------------------------------------------------------------
def _enc_cmds(out, proxy, prores, proxy_size, h264_crf, workers_threads=0):
    vtag = ["-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709"]
    sc = "scale=out_color_matrix=bt709:out_range=tv:flags=lanczos+accurate_rnd+full_chroma_int"
    tag = ",setparams=colorspace=bt709:color_primaries=bt709:color_trc=bt709:range=tv"
    base = ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}",
            "-r", str(FPS), "-i", "-"]
    outs, fc = [], []
    if prores and proxy:
        fc = [f"[0:v]split=2[p][q];[p]{sc},format=yuv422p10le{tag}[pv];"
              f"[q]scale={proxy_size[0]}:{proxy_size[1]}:flags=lanczos:out_color_matrix=bt709:out_range=tv,format=yuv420p{tag}[hv]"]
        outs = [["-map", "[pv]", "-c:v", "prores_ks", "-profile:v", "3", "-vendor", "apl0", "-pix_fmt", "yuv422p10le",
                 *vtag, "-an", out],
                ["-map", "[hv]", "-c:v", "libx264", "-preset", "fast", "-crf", str(h264_crf), "-pix_fmt", "yuv420p",
                 *vtag, "-movflags", "+faststart", "-an", proxy]]
        return base + ["-filter_complex", fc[0]] + outs[0] + outs[1]
    if prores:
        return base + ["-vf", f"{sc},format=yuv422p10le{tag}", "-c:v", "prores_ks", "-profile:v", "3", "-vendor", "apl0",
                       "-pix_fmt", "yuv422p10le", *vtag, "-an", out]
    target = proxy or out
    scl = (f"scale={proxy_size[0]}:{proxy_size[1]}:flags=lanczos:" if proxy_size else "scale=") + "out_color_matrix=bt709:out_range=tv"
    return base + ["-vf", f"{scl},format=yuv420p{tag}", "-c:v", "libx264", "-preset", "fast", "-crf", str(h264_crf),
                   "-pix_fmt", "yuv420p", *vtag, "-movflags", "+faststart", "-an", target]


def _render_chunk(args):
    c, i0, i1 = args
    return [np.ascontiguousarray(c.frame(i / FPS)).tobytes() for i in range(i0, i1)]


_G = {}


def _worker(args):
    i0, i1 = args
    return _render_chunk((_G["clip"], i0, i1))


def render(c, out, proxy=None, prores=True, proxy_size=(1280, 720), h264_crf=20, start=None, end=None,
           workers=0, chunk=12, quiet=False):
    """Render clip `c` to `out` (ProRes 422 HQ .mov).  `proxy` adds an h264 mp4
    (default 1280x720).  prores=False writes only h264 (at `proxy` or `out`);
    set proxy_size=None for full-size h264.  Returns dict with timing."""
    c = clip(c)
    i0 = int(round((start or 0) * FPS))
    i1 = int(round((end if end is not None else c.duration) * FPS))
    n = i1 - i0
    os.makedirs(os.path.dirname(os.path.abspath(out)) or ".", exist_ok=True)
    if proxy:
        os.makedirs(os.path.dirname(os.path.abspath(proxy)) or ".", exist_ok=True)
    if not workers:                  # 0 / None = auto
        workers = max(1, min(8, (os.cpu_count() or 2) - 2))
    if n < 2 * chunk:
        workers = 1
    cmd = _enc_cmds(out, proxy, prores, proxy_size, h264_crf)
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE)
    t0 = time.time()
    try:
        if workers > 1:
            import multiprocessing as mp
            _G["clip"] = c
            ctx = mp.get_context("fork")
            jobs = [(i, min(i + chunk, i1)) for i in range(i0, i1, chunk)]
            with ctx.Pool(workers) as pool:
                done = 0
                for blobs in pool.imap(_worker, jobs):
                    for b in blobs:
                        p.stdin.write(b)
                    done += len(blobs)
                    if not quiet:
                        _progress(done, n, t0)
        else:
            for k, i in enumerate(range(i0, i1)):
                p.stdin.write(np.ascontiguousarray(c.frame(i / FPS)).tobytes())
                if not quiet and k % 30 == 29:
                    _progress(k + 1, n, t0)
        p.stdin.close()
        rc = p.wait()
    except BrokenPipeError:
        rc = p.wait()
    if rc != 0:
        raise RuntimeError(f"ffmpeg failed ({rc}): {' '.join(cmd)}")
    dt = time.time() - t0
    if not quiet:
        sys.stderr.write(f"\r{n} frames in {dt:.1f}s = {n / dt:.2f} fps ({dt / (n / FPS):.1f}s per 1s of output)        \n")
    return dict(frames=n, seconds=dt, fps=n / dt, per_output_second=dt / (n / FPS))


def _progress(done, n, t0):
    dt = time.time() - t0
    sys.stderr.write(f"\r{done}/{n} frames  {done / dt:.1f} fps  eta {(n - done) / max(done / dt, 1e-6):.0f}s   ")
    sys.stderr.flush()


def snap(c, t, path, quality=92):
    """Write one frame (time t) as jpg/png - quick look without encoding."""
    f = clip(c).frame(t)
    os.makedirs(os.path.dirname(os.path.abspath(path)) or ".", exist_ok=True)
    Image.fromarray(f).save(path, quality=quality)


# --------------------------------------------------------------------------
# spec runner: JSON tree -> clip   ({"type": "flicker", "a": "x.png", ...})
# --------------------------------------------------------------------------
REGISTRY = {}


def _build(node):
    if isinstance(node, dict) and "type" in node:
        kw = {k: _build(v) for k, v in node.items() if k != "type"}
        typ = node["type"]
        if typ == "clip":
            return clip(**kw)
        if typ not in REGISTRY:
            raise ValueError(f"unknown device {typ!r}; known: {sorted(REGISTRY)}")
        if "clips" in kw and typ == "sequence":
            return REGISTRY[typ](**kw)
        return REGISTRY[typ](**kw)
    if isinstance(node, list):
        return [_build(x) for x in node]
    return node


def build(spec):
    """Build a clip from a JSON-style tree. Positional clip args are named:
    flicker/wipe/heat: a, b; grid: clips; loupe/pill/footer/counter: clip_."""
    return _build(spec)


REGISTRY.update(flicker=flicker, wipe=wipe, heat=heat, grid=grid, loupe=loupe, pill=pill, card=card,
                footer=footer, counter=counter, title=title, sequence=sequence)


# --------------------------------------------------------------------------
# three-state comparisons (2026-12-21, second unit): STOCK -> OPENQL -> OPENQL + cvar
# Additive: new names only; the two-state devices above are unchanged.
# A state is (kind, text): kind "stock" (grey), "openql" (white, the subject
# off) or "on" (lime, the subject on); text is what the tag says, e.g.
# ("stock", "STOCK"), ("openql", "OPENQL"), ("on", "OPENQL + r_ssgi").
# --------------------------------------------------------------------------
STOCK_GREY = (92, 94, 99)
STATE_STYLE = {
    "stock": dict(bg=(*STOCK_GREY, 235), fg=OFFWHITE, dot=OFFWHITE, fill_dot=False),
    "openql": dict(bg=(*OFFWHITE, 245), fg=INK, dot=INK, fill_dot=False),
    "on": dict(bg=(*LIME, 255), fg=INK, dot=INK, fill_dot=True),
}


def _state(s):
    """('kind', 'text') | 'kind:text' | 'STOCK' / 'OPENQL' / 'OPENQL + x' -> (kind, text)."""
    if isinstance(s, (tuple, list)):
        return str(s[0]), str(s[1])
    s = str(s)
    if ":" in s and s.split(":", 1)[0] in STATE_STYLE:
        k, t = s.split(":", 1)
        return k, t
    u = s.strip().upper()
    if u == "STOCK":
        return "stock", "STOCK"
    if u == "OPENQL":
        return "openql", "OPENQL"
    return "on", s


def state_tag_tile(kind, text, size=1.0, glow=0.0):
    """Rounded tag in the state's colour with a dot (filled for 'on')."""
    st = STATE_STYLE[kind]
    f = font(True, 46 * size)
    h, padx, dot, tr = 88 * size, 38 * size, 20 * size, 3 * size
    w = padx * 2 + dot + 22 * size + text_w(text, f, tr)
    pad = 60 * size

    def paint(d, ss):
        x0, y0 = pad * ss, pad * ss
        if glow > 0.01:
            g = Image.new("RGBA", (int((w + 2 * pad) * ss), int((h + 2 * pad) * ss)), (0, 0, 0, 0))
            rrect(ImageDraw.Draw(g), (x0, y0, (pad + w) * ss, (pad + h) * ss), h * ss / 2,
                  fill=(*st["bg"][:3], int(150 * glow)))
            g = g.filter(ImageFilter.GaussianBlur(16 * size * ss))
            d._image.alpha_composite(g)
        rrect(d, (x0, y0, (pad + w) * ss, (pad + h) * ss), h * ss / 2, fill=st["bg"],
              outline=(255, 255, 255, 40) if kind == "stock" else None, width=int(2 * ss))
        cx, cy, r = (pad + padx + dot / 2) * ss, (pad + h / 2) * ss, dot * ss / 2
        d.ellipse((cx - r, cy - r, cx + r, cy + r), outline=st["dot"], width=int(3.2 * ss))
        if st["fill_dot"]:
            d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=st["dot"])
        draw_text(d, (pad + padx + dot + 22 * size) * ss, (pad + h / 2) * ss, text, font(True, 46 * size * ss),
                  (*st["fg"], 255), tr * ss)

    return tile(w + 2 * pad, h + 2 * pad, paint), pad


def state_tag_overlay(switch_times, states, margin=M, pos="tl", size=1.0):
    """overlay fn: a state tag; states[i] (kind, text) holds from switch_times[i]
    on.  Like flicker_tag_overlay, the tag changes on the frame the picture
    does and the switch is marked by a short glow."""
    states = [_state(s) for s in states]
    cache = {}

    def fn(frame, t):
        i = max(k for k, s in enumerate(switch_times) if s <= t + 1e-9)
        kind, text = states[i]
        q = round(seg(t, switch_times[i], 12 * FR) * 12) if i > 0 else 12
        key = (kind, text, q)
        if key not in cache:
            cache.clear()
            cache[key] = state_tag_tile(kind, text, size, (1.0 - q / 12.0) * (1.0 if kind == "on" else 0.6) if i > 0 else 0.0)
        tl, pad = cache[key]
        x = margin - pad
        y = margin - pad if pos == "tl" else H - margin - tl.height + pad
        enter = ease_out(seg(t, 0, 8 * FR))
        blit(frame, tl, x, y - (1 - enter) * 20, alpha=enter)

    return fn


class FlickerN(Clip):
    """Cycle N clips (same timeline) every `period` s, a state tag top left.
    holds: optional per-state hold multipliers (e.g. [1, 1, 1.5])."""

    def __init__(self, clips, states, period=0.8, cycles=3, duration=None, holds=None, tag="tl"):
        self.clips = clips
        self.states = [_state(s) for s in states]
        n = len(clips)
        holds = holds or [1.0] * n
        self.slots = []                                  # (t0, index)
        t, i = 0.0, 0
        total = duration if duration is not None else period * sum(holds) * cycles
        while t < total - 1e-9:
            self.slots.append((t, i % n))
            t += period * holds[i % n]
            i += 1
        self.duration = total
        self.tag = state_tag_overlay([s[0] for s in self.slots], [self.states[s[1]] for s in self.slots],
                                     pos=tag) if tag else None

    def frame(self, t):
        k = max(j for j, s in enumerate(self.slots) if s[0] <= t + 1e-9)
        f = self.clips[self.slots[k][1]].frame(t)
        if self.tag:
            self.tag(f, t)
        return f


def flicker3(a, b, c, period=0.8, cycles=3, duration=None, kb="auto", subject="", holds=None, states=None, **kw):
    """STOCK (a) -> OPENQL (b) -> OPENQL + subject (c), cycled; STOCK first."""
    st = states or [("stock", "STOCK"), ("openql", "OPENQL"), ("on", "OPENQL + " + subject if subject else "OPENQL + ON")]
    hs = holds or [1.0, 1.0, 1.0]
    d = duration if duration is not None else period * sum(hs) * cycles
    return FlickerN([clip(x, d, kb) for x in (a, b, c)], st, period, cycles, d, hs, **kw)


def states(clip_, events, **kw):
    """State tag over any clip: events = [(t, state), ...] (state as in _state)."""
    c = clip(clip_)
    ev = sorted(((float(t), s) for t, s in events), key=lambda e: e[0])
    if ev[0][0] > 0:
        ev.insert(0, (0.0, ev[0][1]))
    return _wrap_add(c, state_tag_overlay([e[0] for e in ev], [e[1] for e in ev], **kw), c.duration)


def cut(clips, ins=None, durations=None, kb="auto"):
    """Hard cuts between clips: clip i from ins[i] (s) for durations[i] (s)."""
    ins = ins or [0.0] * len(clips)
    out = []
    for i, x in enumerate(clips):
        cl = clip(x, durations[i] if durations else None, kb, start=ins[i]) if isinstance(x, str) else clip(x)
        out.append(cl)
    return Sequence(out, 0.0)


def _divider(out, xl, vis, glow=1.0):
    """Lime divider line (+ glow) along per-row x positions xl (the Wipe look)."""
    if vis <= 0.01:
        return
    cols = np.floor(xl).astype(int)[:, None] + np.arange(-150, 151)[None, :]
    valid = (cols >= 0) & (cols < W)
    colsc = np.clip(cols, 0, W - 1)
    rows = np.arange(H)[:, None]
    ad = np.abs(cols + 0.5 - xl[:, None])
    core = np.clip(2.0 - ad, 0, 1)
    gl = (0.70 * np.exp(-ad / 14) + 0.30 * np.exp(-ad / 55)) * glow
    reg = out[rows, colsc].astype(np.float32)
    reg = reg * (1 - gl[..., None] * vis) + np.array(LIME, np.float32) * gl[..., None] * vis
    reg = reg * (1 - core[..., None] * vis) + np.array([226, 255, 150], np.float32) * core[..., None] * vis
    out[rows, colsc] = np.where(valid[..., None], reg, out[rows, colsc]).astype(np.uint8)


class Wipe3(Clip):
    """Two-step wipe: left of line 1 = a (STOCK), between = b (OPENQL), right
    of line 2 = c (OPENQL + subject).  keys1/keys2 = [(t, pos 0..1), ...]
    (eased; a position < 0 or > 1 keeps that line off screen).  A state tag
    sits above each region while the region is wide enough."""

    def __init__(self, a, b, c, keys1, keys2, angle=0.0, duration=6.0, states=None, glow=1.0):
        self.a, self.b, self.c = a, b, c
        self.k1, self.k2, self.angle, self.duration, self.glow = keys1, keys2, angle, duration, glow
        self.states = [_state(s) for s in (states or ["STOCK", "OPENQL", "OPENQL + ON"])]
        self.tags = [state_tag_tile(k, t, 0.8) for k, t in self.states]

    def frame(self, t):
        p1 = keys_at(self.k1, t)[0] * W
        p2 = max(p1, keys_at(self.k2, t)[0] * W)
        slope = math.tan(math.radians(self.angle))
        ys = np.arange(H, dtype=np.float32)
        x1 = p1 + (ys - H / 2) * slope
        x2 = p2 + (ys - H / 2) * slope
        out = self.c.frame(t)
        fb = self.b.frame(t)
        fa = self.a.frame(t)
        i1 = np.clip(np.floor(x1).astype(int), 0, W)
        i2 = np.clip(np.floor(x2).astype(int), 0, W)
        for y in range(H):
            if i2[y] > 0:
                out[y, :i2[y]] = fb[y, :i2[y]]
            if i1[y] > 0:
                out[y, :i1[y]] = fa[y, :i1[y]]
        vis = ease_out(seg(t, 0, 10 * FR)) * (1 - ease_in(seg(t, self.duration - 8 * FR, 8 * FR)))
        _divider(out, x1, vis * clamp(min(p1, W - p1) / 40.0), self.glow)
        _divider(out, x2, vis * clamp(min(p2, W - p2) / 40.0), self.glow)
        ly = M
        for (tl, pad), lo, hi in zip(self.tags, (0.0, p1, p2), (p1, p2, float(W))):
            room = hi - lo
            tw = tl.width - 2 * pad
            al = clamp((room - tw - 80) / 120.0) * vis
            if al > 0:
                blit(out, tl, (lo + hi) / 2 - tw / 2 - pad, ly - pad, alpha=al)
        return out


def wipe3(a, b, c, keys1=None, keys2=None, angle=0.0, duration=6.0, kb="auto", **kw):
    """Two-step wipe STOCK | OPENQL | OPENQL + subject. Default keys: both lines
    enter from the left, settle at thirds, then the frame resolves to c."""
    d = duration
    k1 = keys1 or [(0, -0.05), (0.8, -0.05), (0.8 + 0.25 * d, 0.33), (d - 1.0, 0.33), (d - 0.3, -0.05)]
    k2 = keys2 or [(0, -0.04), (0.8, -0.04), (0.8 + 0.25 * d, 0.67), (d - 1.0, 0.67), (d - 0.3, -0.04)]
    return Wipe3(clip(a, d, kb), clip(b, d, kb), clip(c, d, kb), k1, k2, angle, d, **kw)


class Split3(Clip):
    """Three states side by side.  mode 'thirds': each third of the frame shows
    that third of its own clip (same framing, static dividers);  mode 'tiles':
    each clip scaled to a third of the width (16:9 tiles, letterboxed)."""

    def __init__(self, clips, states=None, mode="thirds", duration=None, gap=8):
        self.clips, self.mode, self.gap = clips, mode, gap
        self.states = [_state(s) for s in (states or ["STOCK", "OPENQL", "OPENQL + ON"])]
        self.duration = duration or max(c.duration for c in clips)
        self.tags = [state_tag_tile(k, t, 0.8) for k, t in self.states]

    def frame(self, t):
        if self.mode == "thirds":
            out = self.clips[2].frame(t)
            b = self.clips[1].frame(t)
            a = self.clips[0].frame(t)
            w3 = W // 3
            out[:, :2 * w3] = b[:, :2 * w3]
            out[:, :w3] = a[:, :w3]
            vis = ease_out(seg(t, 0, 10 * FR))
            for x in (w3, 2 * w3):
                _divider(out, np.full(H, float(x), np.float32), vis * 0.8)
            centres = (w3 / 2, 1.5 * w3, 2.5 * w3)
            ly = M
        else:
            out = np.full((H, W, 3), INK, np.uint8)
            tw = (W - 2 * self.gap) // 3
            th = int(round(tw * 9 / 16))
            y0 = (H - th) // 2
            for i, c in enumerate(self.clips):
                im = c.frame_scaled(min(t, c.duration), (tw, th))
                out[y0:y0 + th, i * (tw + self.gap):i * (tw + self.gap) + tw] = np.asarray(im)
            centres = tuple(i * (tw + self.gap) + tw / 2 for i in range(3))
            ly = y0 + th + 40
        for (tl, pad), cx in zip(self.tags, centres):
            e = ease_out(seg(t, 0.15, 8 * FR))
            blit(out, tl, cx - (tl.width - 2 * pad) / 2 - pad, ly - pad, alpha=e)
        return out


def split3(a, b, c, mode="thirds", duration=None, kb="auto", **kw):
    d = duration or 5.0
    return Split3([clip(x, d, kb) for x in (a, b, c)], mode=mode, duration=d, **kw)


REGISTRY.update(flicker3=flicker3, wipe3=wipe3, split3=split3, states=states, cut=cut)


# --------------------------------------------------------------------------
# CLI
# --------------------------------------------------------------------------
def _kv_list(vals, conv):
    return [conv(v) for v in vals]


def _parse_pills(items):
    out = []
    for it in items or []:
        t, _, txt = it.partition(":")
        out.append((float(t), txt if txt.strip() and txt.strip().lower() != "none" else None))
    return out


def _parse_center(s):
    x, y = [float(v) for v in s.split(",")]
    return (x * W, y * H) if x <= 1.0 and y <= 1.0 else (x, y)


def _parse_keys(s, ncomp=1):
    keys = []
    for part in s.split(";"):
        t, _, v = part.partition(":")
        vals = [float(x) for x in v.split(",")]
        keys.append((float(t), *vals))
    return keys


def main(argv=None):
    ap = argparse.ArgumentParser(prog="showcomp", description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    def common(p, inputs=0, multi=False):
        if multi:
            p.add_argument("inputs", nargs="+", help="images / videos")
        for i in range(inputs):
            p.add_argument(f"in{i + 1}", metavar="ab"[i].upper(), help="image or video")
        p.add_argument("-o", "--out", help="output .mov (ProRes 422 HQ)")
        p.add_argument("--proxy", help="also write a 1280x720 h264 proxy mp4")
        p.add_argument("--h264-only", action="store_true", help="skip ProRes, write only h264 (to --out)")
        p.add_argument("--full-size", action="store_true", help="with --h264-only: keep 2560x1440")
        p.add_argument("--crf", type=int, default=20)
        p.add_argument("--duration", type=float)
        p.add_argument("--no-kb", action="store_true", help="no Ken Burns on still images")
        p.add_argument("--pill", action="append", metavar="T:'name value'",
                       help="cvar pill event, repeatable (T seconds; use 'T:none' to hide)")
        p.add_argument("--workers", type=int, default=0, help="render frames in N processes (0 = auto)")
        p.add_argument("--snap", type=float, metavar="T", help="write frame at T to --out (jpg/png) and exit")
        p.add_argument("--start", type=float)
        p.add_argument("--end", type=float)

    p = sub.add_parser("flicker", help="alternate A/B with an animated ON/OFF tag")
    common(p, 2)
    p.add_argument("--period", type=float, default=0.8)
    p.add_argument("--cycles", type=int, default=4)

    p = sub.add_parser("wipe", help="lime divider, left A/OFF right B/ON")
    common(p, 2)
    p.add_argument("--keys", help="'t:pos;t:pos;...' pos 0..1 (default: a sweep left/right/centre)")
    p.add_argument("--angle", type=float, default=0.0)

    p = sub.add_parser("heat", help="difference map, dark -> lime -> white")
    common(p, 2)
    p.add_argument("--gain", type=float, default=8.0)
    p.add_argument("--blur", type=float, default=1.2)

    p = sub.add_parser("grid", help="tile N clips")
    common(p, multi=True)
    p.add_argument("--labels", help="comma list; 'name=value' renders as cvar style")
    p.add_argument("--cols", type=int, default=2)
    p.add_argument("--gap", type=int, default=6)
    p.add_argument("--highlight", type=int)
    p.add_argument("--no-intro", action="store_true", help="all cells on screen from the first frame")

    p = sub.add_parser("loupe", help="circular magnifier")
    common(p, 1)
    p.add_argument("--center", default="0.5,0.5", help="x,y px (or both <=1 -> normalised)")
    p.add_argument("--radius", type=float, default=260)
    p.add_argument("--zoom", type=float, default=4.0)
    p.add_argument("--key", action="append", metavar="T:cx,cy,r,zoom", help="keyframe (px), repeatable")
    p.add_argument("--mode", choices=["lens", "inset"], default="lens")
    p.add_argument("--place", help="inset bubble centre x,y px")

    p = sub.add_parser("pill", help="cvar pill over a clip")
    common(p, 1)

    p = sub.add_parser("card", help="chapter card")
    common(p)
    p.add_argument("--pr", required=True)
    p.add_argument("--title", required=True)
    p.add_argument("--stats", default="")
    p.add_argument("--deps", nargs="*", default=[])
    p.add_argument("--cvars", nargs="*", default=[])
    p.add_argument("--note", default="")
    p.add_argument("--bg", help="optional clip behind the card")

    p = sub.add_parser("footer", help="bottom bar: cost / default / applies")
    common(p)
    p.add_argument("--clip")
    p.add_argument("--cost", default="0.42 ms/frame")
    p.add_argument("--note", default="Titan RTX \u00b7 1440p")
    p.add_argument("--default", default="off")
    p.add_argument("--mode", default="latched", choices=["latched", "live"])

    p = sub.add_parser("counter", help="big animated number")
    common(p)
    p.add_argument("--clip")
    p.add_argument("--from", dest="start_v", type=float, default=0)
    p.add_argument("--to", dest="end_v", type=float, default=171)
    p.add_argument("--label", default="")
    p.add_argument("--sub", default="")
    p.add_argument("--prefix", default="")
    p.add_argument("--suffix", default="")
    p.add_argument("--decimals", type=int, default=0)
    p.add_argument("--count-start", type=float, default=0.3, help="s when the count starts")
    p.add_argument("--count-dur", type=float, default=1.6, help="s the count takes")
    p.add_argument("--size", type=int, default=420, help="number height, px")
    p.add_argument("--pos", help="x,y centre of the number (default: frame centre)")
    p.add_argument("--dim", type=float, default=0.55, help="dim the clip behind (0 = keep it bright)")
    p.add_argument("--scrim", type=float, default=0.0, help="soft dark ellipse behind the number (0..1)")

    p = sub.add_parser("title", help="wordmark + subtitle")
    common(p)
    p.add_argument("--subtitle", default="14 pull requests \u00b7 ~82,000 lines of code \u00b7 one frame at a time")
    p.add_argument("--bg")

    p = sub.add_parser("spec", help="render a JSON device tree")
    common(p)
    p.add_argument("json")

    a = ap.parse_args(argv)
    kb = "none" if getattr(a, "no_kb", False) else "auto"
    d = a.duration
    c = None
    if a.cmd == "flicker":
        c = flicker(a.in1, a.in2, a.period, a.cycles, d, kb)
    elif a.cmd == "wipe":
        c = wipe(a.in1, a.in2, _parse_keys(a.keys) if a.keys else None, a.angle, d or 6.0, kb)
    elif a.cmd == "heat":
        c = heat(a.in1, a.in2, a.gain, d or 4.0, kb, blur=a.blur)
    elif a.cmd == "grid":
        labs = None
        if a.labels:
            labs = [tuple(x.split("=", 1)) if "=" in x else x for x in a.labels.split(",")]
        c = grid(a.inputs, labs, a.cols, a.gap, d, kb, highlight=a.highlight, intro=not a.no_intro)
    elif a.cmd == "loupe":
        keys = [tuple([float(v) for v in [k.partition(":")[0]] + k.partition(":")[2].split(",")]) for k in (a.key or [])] or None
        c = loupe(a.in1, _parse_center(a.center), a.radius, a.zoom, keys, d or 4.0, kb, mode=a.mode,
                  place=tuple(float(v) for v in a.place.split(",")) if a.place else None)
    elif a.cmd == "pill":
        c = clip(a.in1, d or 5.0, kb)
    elif a.cmd == "card":
        c = card(a.pr, a.title, a.stats, a.deps, a.cvars, a.note, d or 3.0, a.bg)
    elif a.cmd == "footer":
        c = footer(a.clip, a.cost, a.default, a.mode, a.note, duration=d or 2.0)
    elif a.cmd == "counter":
        c = counter(a.clip, a.start_v, a.end_v, a.label, a.sub, a.prefix, a.suffix, a.decimals,
                    duration=d, t0=a.count_start, dur=a.count_dur, size=a.size, dim_=a.dim, scrim=a.scrim,
                    pos=tuple(float(v) for v in a.pos.split(",")) if a.pos else "center")
    elif a.cmd == "title":
        c = title(a.subtitle, d or 5.0, a.bg)
    elif a.cmd == "spec":
        with open(a.json) as fh:
            c = build(json.load(fh))
    if getattr(a, "pill", None) and a.cmd != "spec":
        c = pill(c, _parse_pills(a.pill))
    if a.snap is not None:
        snap(c, a.snap, a.out or "snap.jpg")
        return 0
    if not a.out:
        ap.error("-o/--out is required")
    prores = not a.h264_only
    render(c, a.out, proxy=a.proxy, prores=prores, h264_crf=a.crf, workers=a.workers,
           proxy_size=None if (a.h264_only and a.full_size) else (1280, 720), start=a.start, end=a.end)
    return 0


if __name__ == "__main__":
    sys.exit(main())
