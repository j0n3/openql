#!/usr/bin/env python3
"""dronecomp.py - chapter 10c: the demo camera director's spline seen from outside.

The observer take (a fixed `dc move` camera) gets the drone take's `dc key` spline projected into it with the
same maths the engine uses (Catmull-Rom through the keys, end keys repeated; angles eased smooth, the short way;
horizontal fov across the full width; Q3 AngleVectors), a camera glyph riding it, the keys as markers, the
command lines as a console block (the active segment lit), and the drone's own view as picture in picture.

  dronecomp.py OBSERVER_SPEC DRONE_SPEC OBSERVER.mkv DRONE.mkv -o OUT.mov --proxy OUT.mp4 [--pip-in 0.6]

Both takes must start at the same demo time and run at 1x (both specs' "start").
"""
import argparse, json, math, os, re, sys
import numpy as np
from PIL import Image, ImageDraw

sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tmp", "kit-git", "comp"))
import showcomp as S  # noqa: E402

W, H = S.W, S.H


def basis(pitch, yaw, roll=0.0):
    p, y, r = math.radians(pitch), math.radians(yaw), math.radians(roll)
    sp, cp, sy, cy, sr, cr = math.sin(p), math.cos(p), math.sin(y), math.cos(y), math.sin(r), math.cos(r)
    f = np.array([cp * cy, cp * sy, -sp])
    rt = np.array([-sr * sp * cy + cr * sy, -sr * sp * sy - cr * cy, -sr * cp])
    up = np.array([cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp])
    return f, rt, up


class Cam:
    def __init__(self, pos, ang, fov):
        self.pos = np.array(pos, float)
        self.f, self.r, self.u = basis(*ang)
        self.foc = (W / 2) / math.tan(math.radians(fov / 2))

    def project(self, P, near=8.0):
        d = np.asarray(P, float) - self.pos
        z = d @ self.f
        if z < near:
            return None
        return (W / 2 + self.foc * (d @ self.r) / z, H / 2 - self.foc * (d @ self.u) / z, z)


def smooth(f):
    return f * f * (3 - 2 * f)


def adelta(b, a):
    d = (b - a) % 360.0
    return d - 360.0 if d > 180.0 else d


class Path:
    """the engine's CG_PathAt"""

    def __init__(self, keys, look=None, rolls=()):
        self.k = sorted(keys, key=lambda k: k["t"])
        self.look, self.rolls = look, list(rolls)

    def at(self, t):
        k = self.k
        t = min(max(t, k[0]["t"]), k[-1]["t"])
        i = 0
        while i < len(k) - 2 and t > k[i + 1]["t"]:
            i += 1
        f = (t - k[i]["t"]) / max(k[i + 1]["t"] - k[i]["t"], 0.001)
        p0, p1, p2, p3 = (np.array(k[j]["o"], float) for j in (max(i - 1, 0), i, i + 1, min(i + 2, len(k) - 1)))
        f2, f3 = f * f, f * f * f
        o = 0.5 * (2 * p1 + (-p0 + p2) * f + (2 * p0 - 5 * p1 + 4 * p2 - p3) * f2 + (-p0 + 3 * p1 - 3 * p2 + p3) * f3)
        e = smooth(f)
        a = [k[i]["a"][j] + adelta(k[i + 1]["a"][j], k[i]["a"][j]) * e for j in range(3)]
        fov = k[i]["fov"] + (k[i + 1]["fov"] - k[i]["fov"]) * e
        if self.look and self.look[0] <= t <= self.look[1]:       # the engine's dc look (no blend)
            a = aim_angles(o, self.look[2])
        act = [r for r in self.rolls if r[0] <= t <= r[1]]
        if act:
            r = act[-1]
            a[2] += r[2] + (r[3] - r[2]) * ease((t - r[0]) / max(r[1] - r[0], 0.001), r[4])
        return o, a, fov, i


def parse_mods(spec):
    """dc look <t0> <t1> x,y,z [blend] (a fixed point only) and dc roll <t0> <t1> r0 r1 [ease]"""
    look, rolls = None, []
    for c in spec["camera"]:
        for ln in c.split(";"):
            v = ln.split()
            if len(v) >= 5 and v[:2] == ["dc", "look"] and v[4].count(",") == 2:
                look = (float(v[2]), float(v[3]), np.array([float(x) for x in v[4].split(",")]))
            elif len(v) >= 6 and v[:2] == ["dc", "roll"]:
                rolls.append((float(v[2]), float(v[3]), float(v[4]), float(v[5]), v[6] if len(v) > 6 else "smooth"))
    return look, rolls


def ease(f, kind):
    f = min(max(f, 0.0), 1.0)
    return {"linear": f, "in": f * f, "out": 1 - (1 - f) * (1 - f)}.get(kind, smooth(f))


def aim_angles(frm, at):
    d = np.asarray(at, float) - np.asarray(frm, float)
    yaw = math.degrees(math.atan2(d[1], d[0]))
    pitch = -math.degrees(math.atan2(d[2], math.hypot(d[0], d[1])))
    return [pitch, yaw, 0.0]


def parse_keys(spec):
    keys, lines = [], []
    for c in spec["camera"]:
        for ln in c.split(";"):
            v = ln.split()
            if len(v) >= 9 and v[0] == "dc" and v[1] == "key":
                n = [float(x) for x in v[2:10]]
                keys.append({"t": n[0], "o": n[1:4], "a": n[4:7], "fov": n[7]})
                lines.append(" ".join(v))
    return keys, lines


def parse_move(spec):
    for c in spec["camera"]:
        m = re.match(r"dc move \S+ \S+ (\S+) \S+ (\S+) \S+ (\S+)", c.strip())
        if m:
            pos = [float(x) for x in m.group(1).split(",")]
            ang = [float(x) for x in m.group(3).split(",")]
            return pos, ang, float(m.group(2))
    raise SystemExit("observer spec has no fixed `dc move` camera")


def short_line(ln):
    v = ln.split()           # dc key t x y z pitch yaw roll fov -> keep it readable
    return "dc key %s  %s %s %s  fov %s" % (v[2], v[3], v[4], v[5], v[9] if len(v) > 9 else v[-1])


class DroneComp(S.Clip):
    def __init__(self, obs_clip, drone_clip, obs_cam, path, lines, t0, pip_in=0.6, glyph=26.0, extra=()):
        self.extra = list(extra)
        self.obs, self.drone, self.cam, self.path, self.lines = obs_clip, drone_clip, obs_cam, path, lines
        self.t0, self.pip_in, self.glyph = t0, pip_in, glyph
        self.duration = min(obs_clip.duration, drone_clip.duration)
        ts = np.linspace(path.k[0]["t"], path.k[-1]["t"], 600)
        self.samples = [(t, path.at(t)[0]) for t in ts]

    # ---------------------------------------------------------------- drawing
    def _polyline(self, d, pts, ss, fill, width, dash=None):
        seg = []
        for p in pts:
            if p is None:
                if len(seg) > 1:
                    self._stroke(d, seg, ss, fill, width, dash)
                seg = []
            else:
                seg.append((p[0] * ss, p[1] * ss))
        if len(seg) > 1:
            self._stroke(d, seg, ss, fill, width, dash)

    def _stroke(self, d, seg, ss, fill, width, dash):
        if not dash:
            d.line(seg, fill=fill, width=int(width * ss), joint="curve")
            return
        on, off = dash[0] * ss, dash[1] * ss
        acc, draw = 0.0, True
        for a, b in zip(seg, seg[1:]):
            L = math.dist(a, b)
            pos = 0.0
            while pos < L:
                step = min((on if draw else off) - acc, L - pos)
                if draw:
                    u0, u1 = pos / L, (pos + step) / L
                    d.line([(a[0] + (b[0] - a[0]) * u0, a[1] + (b[1] - a[1]) * u0),
                            (a[0] + (b[0] - a[0]) * u1, a[1] + (b[1] - a[1]) * u1)], fill=fill, width=int(width * ss))
                pos += step
                acc += step
                if acc >= (on if draw else off) - 1e-6:
                    acc, draw = 0.0, not draw

    def frame(self, t):
        f = self.obs.frame(t)
        T = self.t0 + t
        o, a, fov, seg = self.path.at(T)
        ss = 2
        ov = Image.new("RGBA", (W * ss, H * ss), (0, 0, 0, 0))
        d = ImageDraw.Draw(ov)
        # spline: ahead dashed, flown solid lime
        ahead = [self.cam.project(p) if tt >= T else None for tt, p in self.samples]
        flown = [self.cam.project(p) if tt <= T else None for tt, p in self.samples]
        self._polyline(d, ahead, ss, (246, 247, 250, 150), 3, dash=(14, 10))
        self._polyline(d, flown, ss, S.LIME + (235,), 5)
        # keys
        fk = S.font(True, 26 * ss)
        for n, k in enumerate(self.path.k):
            p = self.cam.project(k["o"])
            if p is None:
                continue
            x, y = p[0] * ss, p[1] * ss
            r = 9 * ss
            hit = T >= k["t"]
            d.ellipse((x - r, y - r, x + r, y + r), fill=(S.LIME + (255,)) if hit else (11, 11, 12, 200),
                      outline=S.LIME + (255,), width=3 * ss)
            S.draw_text(d, x + 18 * ss, y, "K%d" % (n + 1), fk, (246, 247, 250, 230))
        # camera glyph: a frustum pyramid at the drone, along its view
        cf, cr, cu = basis(*a)
        g = self.glyph
        half = math.tan(math.radians(fov / 2))
        apex = np.array(o)
        base_c = apex + cf * g * 1.6
        corners = [base_c + cr * sx * g * half + cu * sy * g * half * 9 / 16 for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        pa, pc = self.cam.project(apex), [self.cam.project(c) for c in corners]
        if pa and all(pc):
            P = [(q[0] * ss, q[1] * ss) for q in pc]
            d.polygon(P, fill=S.LIME + (70,), outline=S.LIME + (255,), width=3 * ss)
            for q in P:
                d.line([(pa[0] * ss, pa[1] * ss), q], fill=S.LIME + (255,), width=3 * ss)
            # "up" tick so the roll/pitch reads
            top = self.cam.project(base_c + cu * g * half * 9 / 16 * 1.6)
            if top:
                d.line([((P[2][0] + P[3][0]) / 2, (P[2][1] + P[3][1]) / 2), (top[0] * ss, top[1] * ss)],
                       fill=S.LIME + (255,), width=3 * ss)
            r = 6 * ss
            d.ellipse((pa[0] * ss - r, pa[1] * ss - r, pa[0] * ss + r, pa[1] * ss + r), fill=(246, 247, 250, 255))
        ov = ov.resize((W, H), Image.LANCZOS)
        S.blit(f, ov, 0, 0)
        self._console(f, seg, T)
        self._pip(f, t)
        return f

    def _console(self, f, seg, T):
        fm = S.font(False, 30)
        fb = S.font(True, 30)
        lh = 46
        rows = [short_line(l) for l in self.lines] + self.extra
        w = max(S.text_w(r, fb) for r in rows) + 64
        h = lh * len(rows) + 40
        x0, y0 = S.M, H - S.M - h

        def paint(d, ss):
            S.rrect(d, (0, 0, w * ss, h * ss), 18 * ss, fill=(11, 11, 12, 200))
            for n, l in enumerate(self.lines):
                live = n == seg or n == seg + 1
                cy = (20 + lh * n + lh / 2) * ss
                if n == seg + 1 or (n == seg and T >= self.path.k[-1]["t"] - 1e-3):
                    pass
                fnt = S.font(live, 30 * ss)
                col = S.LIME + (255,) if live else (246, 247, 250, 150)
                S.draw_text(d, 32 * ss, cy, short_line(l), fnt, col)
            for n, r in enumerate(self.extra):
                cy = (20 + lh * (len(self.lines) + n) + lh / 2) * ss
                S.draw_text(d, 32 * ss, cy, r, S.font(False, 30 * ss), (246, 247, 250, 150))
        S.blit(f, S.tile(w, h, paint), x0, y0)

    def _pip(self, f, t):
        u = S.ease_out(S.clamp((t - self.pip_in) / 0.35)) if self.pip_in is not None else 1.0
        if u <= 0:
            return
        pw, ph = 864, 486
        x0, y0 = W - S.M - pw, S.M + 44
        img = Image.fromarray(self.drone.frame(t)).resize((pw, ph), Image.LANCZOS)
        mask = Image.new("L", (pw, ph), 0)
        ImageDraw.Draw(mask).rounded_rectangle((0, 0, pw - 1, ph - 1), radius=16, fill=255)
        rgba = img.convert("RGBA")
        rgba.putalpha(mask)
        dy = int((1 - u) * 30)
        S.blit(f, rgba, x0, y0 + dy, alpha=u)

        def paint(d, ss):
            S.rrect(d, (0, 0, (pw + 8) * ss, (ph + 8) * ss), 20 * ss, outline=S.LIME + (255,), width=4 * ss)
        S.blit(f, S.tile(pw + 8, ph + 8, paint), x0 - 4, y0 - 4 + dy, alpha=u)
        fl = S.font(True, 30)

        def lab(d, ss):
            S.draw_text(d, 0, 18 * ss, "DRONE VIEW", S.font(True, 30 * ss), S.LIME + (255,), tracking=3 * ss)
        S.blit(f, S.tile(S.text_w("DRONE VIEW", fl, 3) + 8, 40, lab), x0, y0 - 46 + dy, alpha=u)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("observer_spec")
    ap.add_argument("drone_spec")
    ap.add_argument("observer")
    ap.add_argument("drone")
    ap.add_argument("-o", required=True)
    ap.add_argument("--proxy")
    ap.add_argument("--pip-in", type=float, default=0.6)
    ap.add_argument("--snap", type=float, help="write one jpg at this time instead of rendering")
    a = ap.parse_args()
    os_, ds = json.load(open(a.observer_spec)), json.load(open(a.drone_spec))
    pos, ang, fov = parse_move(os_)
    keys, lines = parse_keys(ds)
    look, rolls = parse_mods(ds)
    extra = [" ".join(c.split()) for c in ds["camera"] if c.split()[:2] == ["dc", "look"]]
    if rolls:
        extra.append("dc roll  %s" % "  ".join("%g" % r[3] for r in rolls[:-1]) + "  (banking)")
    if abs(os_["start"] - ds["start"]) > 1e-3:
        raise SystemExit("takes start at different demo times")
    c = DroneComp(S.clip(a.observer), S.clip(a.drone), Cam(pos, ang, fov), Path(keys, look, rolls), lines, os_["start"], a.pip_in, extra=extra)
    if a.snap is not None:
        Image.fromarray(c.frame(a.snap)).save(a.o, quality=92)
        return
    S.render(c, a.o, proxy=a.proxy)


if __name__ == "__main__":
    main()
