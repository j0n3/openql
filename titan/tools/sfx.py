#!/usr/bin/env python3
"""sfx.py - procedural sound effects for the showcase (no samples, no licences).

  sfx.py            writes audio/sfx/<id>.wav (48 kHz, 24-bit, stereo) and
                    review/audio/sfx-preview.mp3 (all of them, spaced, with names in sfx-preview.txt)

ids: hit (card in), click (flicker toggle), whoosh (drone departure, wipe),
riser (into a reveal; ends at its last sample, place it so the end lands on the cut),
subdrop (freeze start), tick (counter). Everything is synthesised with numpy/scipy
from sines and filtered noise with a fixed seed, so a rerun gives the same files.
"""
import os
import subprocess

import numpy as np
from scipy import signal
from scipy.io import wavfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SR = 48000
OUT = os.path.join(ROOT, "audio", "sfx")
PREVIEW = os.path.join(ROOT, "review", "audio")
rng = np.random.default_rng(20261221)


def t_(dur):
    return np.arange(int(dur * SR)) / SR


def sweep(f0, f1, dur, curve="exp"):
    t = t_(dur)
    if curve == "exp":
        f = f0 * (f1 / f0) ** (t / dur)
    else:
        f = f0 + (f1 - f0) * (t / dur)
    return np.sin(2 * np.pi * np.cumsum(f) / SR)


def noise(dur, color="white"):
    n = rng.standard_normal(int(dur * SR))
    if color == "pink":
        b, a = [0.049922035, -0.095993537, 0.050612699, -0.004408786], [1, -2.494956002, 2.017265875, -0.522189400]
        n = signal.lfilter(b, a, n)
    return n / (np.abs(n).max() + 1e-9)


def bp(x, lo, hi, order=2):
    sos = signal.butter(order, [lo, hi], "bandpass", fs=SR, output="sos")
    return signal.sosfilt(sos, x)


def lp(x, f, order=2):
    return signal.sosfilt(signal.butter(order, f, "lowpass", fs=SR, output="sos"), x)


def hp(x, f, order=2):
    return signal.sosfilt(signal.butter(order, f, "highpass", fs=SR, output="sos"), x)


def env_exp(dur, tau, attack=0.002):
    t = t_(dur)
    e = np.exp(-t / tau)
    a = np.clip(t / attack, 0, 1) if attack > 0 else 1
    return e * a


def moving_bp(x, f0, f1, q=1.6, block=256):
    """band-pass whose centre glides f0 -> f1 (exp), block-wise with carried state"""
    out = np.zeros_like(x)
    n = len(x)
    zi = None
    for i in range(0, n, block):
        u = i / max(1, n - 1)
        fc = f0 * (f1 / f0) ** u
        lo, hi = fc / (1 + 1 / (2 * q)), min(fc * (1 + 1 / (2 * q)), SR / 2 - 100)
        sos = signal.butter(2, [lo, hi], "bandpass", fs=SR, output="sos")
        if zi is None:
            zi = np.zeros((sos.shape[0], 2))
        out[i:i + block], zi = signal.sosfilt(sos, x[i:i + block], zi=zi)
    return out


def stereo(x, width=0.0, delay_ms=0.0):
    """mono -> stereo; width adds a short decorrelated copy on the right"""
    if width <= 0:
        return np.stack([x, x], 1)
    d = int(delay_ms * SR / 1000)
    r = np.concatenate([np.zeros(d), x])[:len(x)]
    return np.stack([x, (1 - width) * x + width * r], 1)


def norm(x, peak_db):
    return x / (np.abs(x).max() + 1e-12) * 10 ** (peak_db / 20)


def fade_out(x, dur):
    n = min(len(x), int(dur * SR))
    x = x.copy()
    x[-n:] *= np.linspace(1, 0, n) ** 2
    return x


def hit():
    d = 2.2
    body = sweep(95, 36, d) * env_exp(d, 0.55, 0.003)
    sub = np.sin(2 * np.pi * 42 * t_(d)) * env_exp(d, 0.9, 0.01) * 0.6
    thump = lp(noise(d), 180, 4) * env_exp(d, 0.05, 0.001) * 1.4
    air = bp(noise(d, "pink"), 300, 2400) * env_exp(d, 0.35, 0.002) * 0.10
    x = body + sub + thump + air
    x = fade_out(x, 0.6)
    return stereo(norm(x, -3.0), 0.25, 11)


def click():
    d = 0.06
    tick = np.sin(2 * np.pi * 2400 * t_(d)) * env_exp(d, 0.004, 0.0005)
    snap = bp(noise(d), 1500, 7000) * env_exp(d, 0.0025, 0.0002) * 0.8
    body = np.sin(2 * np.pi * 380 * t_(d)) * env_exp(d, 0.012, 0.001) * 0.5
    x = tick + snap + body
    return stereo(norm(x, -12.0))


def whoosh():
    d = 1.1
    n = noise(d, "pink")
    x = moving_bp(n, 260, 2600, q=1.3)
    t = t_(d)
    e = np.sin(np.pi * np.clip(t / d, 0, 1)) ** 2.2          # swell and fade
    e *= np.clip((t / d) / 0.62, 0, 1) ** 0.6 + 0.0
    x = x * e
    # slight pan from left to right as it passes
    pan = np.clip(t / d, 0, 1)
    st = np.stack([x * np.cos(pan * np.pi / 2 * 0.6 + 0.2), x * np.sin(pan * np.pi / 2 * 0.6 + 0.6)], 1)
    return norm(st, -6.0)


def riser():
    d = 1.6
    t = t_(d)
    u = t / d
    tone = sweep(180, 1100, d) * 0.35 + sweep(181.5, 1104, d) * 0.35   # gentle beating
    air = moving_bp(noise(d, "pink"), 400, 6000, q=1.0) * 0.9
    x = (tone + air) * u ** 2.4
    x[-int(0.004 * SR):] *= np.linspace(1, 0, int(0.004 * SR))       # ends clean on the cut
    return stereo(norm(x, -6.0), 0.4, 7)


def subdrop():
    d = 1.8
    x = sweep(78, 26, d) * env_exp(d, 0.7, 0.004)
    x += lp(noise(d), 120, 4) * env_exp(d, 0.04, 0.001) * 0.6
    x = fade_out(x, 0.5)
    return stereo(norm(x, -3.0))


def tick():
    d = 0.03
    x = np.sin(2 * np.pi * 3600 * t_(d)) * env_exp(d, 0.0025, 0.0003)
    x += np.sin(2 * np.pi * 1800 * t_(d)) * env_exp(d, 0.004, 0.0003) * 0.4
    return stereo(norm(hp(x, 600), -16.0))


SFX = {"hit": hit, "click": click, "whoosh": whoosh, "riser": riser, "subdrop": subdrop, "tick": tick}


def main():
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(PREVIEW, exist_ok=True)
    seq, names, t = [], [], 0.0
    gap = np.zeros((int(0.7 * SR), 2))
    for k, fn in SFX.items():
        x = fn().astype(np.float32)
        x0 = x
        wavfile.write(os.path.join(OUT, k + ".wav"), SR, x)
        if k == "tick":                      # preview a counter: ticks every 70 ms
            run = np.zeros((int(1.2 * SR), 2), np.float32)
            for i in range(16):
                s = int(i * 0.07 * SR)
                run[s:s + len(x)] += x
            x = run
        names.append(f"{t:5.2f}s {k}")
        seq += [x, gap]
        t += (len(x) + len(gap)) / SR
        print(f"{k:8s} {len(x0) / SR:5.2f} s  peak {20 * np.log10(np.abs(x0).max()):6.1f} dBFS")
    tmp = os.path.join(OUT, ".preview.wav")
    wavfile.write(tmp, SR, np.concatenate(seq).astype(np.float32))
    mp3 = os.path.join(PREVIEW, "sfx-preview.mp3")
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", tmp, "-c:a", "libmp3lame", "-b:a", "192k", mp3], check=True)
    os.replace(tmp, os.path.join(OUT, "preview.wav"))
    with open(os.path.join(PREVIEW, "sfx-preview.txt"), "w") as f:
        f.write("\n".join(names) + "\n")
    # 24-bit pcm for the kit
    for k in SFX:
        p = os.path.join(OUT, k + ".wav")
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", p, "-c:a", "pcm_s24le", p + ".tmp.wav"], check=True)
        os.replace(p + ".tmp.wav", p)
    print("->", OUT, mp3)


if __name__ == "__main__":
    main()
