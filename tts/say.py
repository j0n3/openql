#!/usr/bin/env python3
"""Voice-over renderer: TSV (id<TAB>speaker<TAB>instruct<TAB>text) -> 48 kHz mono wavs.

Qwen3-TTS 12Hz 1.7B CustomVoice via MLX Audio. Run with the env that has mlx_audio:
  ~/.local/share/openql-qwen/env/bin/python tts/say.py tts/test-lines.tsv OUT_DIR --takes 2
Seeds are deterministic (crc32(id/speaker/take) + --seed), so reruns reproduce takes.
Each wav: silence-trimmed (60 ms kept), two-pass ffmpeg loudnorm to -16 LUFS, 48 kHz mono s16.
Also writes lines.json (durations, loudness, peak, compute time) and optionally an mp3 preview.
"""
import argparse, csv, json, os, subprocess, sys, time, wave, zlib
from pathlib import Path

import numpy as np

DEFAULT_MODEL = Path.home() / ".local/share/openql-qwen/models/qwen3-tts"  # = Qwen3-TTS-12Hz-1.7B-CustomVoice
GEN = dict(language="english", max_tokens=256, stream=False, temperature=0.9,
           top_k=50, top_p=1.0, repetition_penalty=1.05)
OUT_RATE = 48000
KEEP_S = 0.060
TRIM_DB = -48.0   # frame-RMS threshold relative to full scale


def ffmpeg(args, data=None):
    p = subprocess.run(["ffmpeg", "-hide_banner", "-nostdin", *args], input=data,
                       capture_output=True)
    if p.returncode:
        sys.exit(p.stderr.decode()[-2000:])
    return p


def trim(audio, rate):
    """Cut leading/trailing silence, keep KEEP_S on both sides."""
    hop = int(rate * 0.010)
    n = len(audio) // hop
    if n == 0:
        return audio
    rms = np.sqrt((audio[: n * hop].reshape(n, hop) ** 2).mean(axis=1) + 1e-12)
    live = np.nonzero(20 * np.log10(rms) > TRIM_DB)[0]
    if live.size == 0:
        return audio
    keep = int(KEEP_S * rate)
    a = max(0, live[0] * hop - keep)
    b = min(len(audio), (live[-1] + 1) * hop + keep)
    out = audio[a:b].copy()
    f = min(int(0.020 * rate), len(out) // 2)  # 20 ms fades: no clicks at the cut
    out[:f] *= np.linspace(0, 1, f); out[len(out) - f:] *= np.linspace(1, 0, f)
    return out


def loudnorm(audio, rate, target=-16.0, tp=-1.5, lra=11.0):
    """Normalise to `target` LUFS and resample to 48 kHz mono s16.

    ffmpeg loudnorm (two-pass, linear) first; on clips this short it can fall back to
    dynamic mode and land off target, so a measured gain + limiter trim finishes the job.
    """
    raw = audio.astype("<f4").tobytes()
    src = ["-f", "f32le", "-ar", str(rate), "-ac", "1", "-i", "pipe:0"]
    f = f"loudnorm=I={target}:TP={tp}:LRA={lra}"
    m = ffmpeg([*src, "-af", f + ":print_format=json", "-f", "null", "-"], raw).stderr.decode()
    stats = json.loads(m[m.rindex("{"): m.rindex("}") + 1])
    f2 = (f"{f}:measured_I={stats['input_i']}:measured_TP={stats['input_tp']}:"
          f"measured_LRA={stats['input_lra']}:measured_thresh={stats['input_thresh']}:"
          f"offset={stats['target_offset']}:linear=true")
    out = ffmpeg([*src, "-af", f"{f2},aresample={OUT_RATE}", "-f", "s16le", "-ac", "1",
                  "-ar", str(OUT_RATE), "pipe:1"], raw).stdout
    pcm = np.frombuffer(out, dtype="<i2")
    for _ in range(3):  # trim residual error (within 0.3 LU is fine)
        lufs = measure(pcm)[0]
        if abs(lufs - target) < 0.3:
            break
        x = pcm.astype(np.float32) / 32768 * 10 ** ((target - lufs) / 20)
        lim = 10 ** (tp / 20)
        x = np.where(np.abs(x) > lim, np.sign(x) * (lim + np.tanh((np.abs(x) - lim) / 0.05) * 0.05 * 0.3), x)
        x = np.clip(x, -lim * 1.02, lim * 1.02)
        pcm = np.round(x * 32768).astype("<i2")
    return pcm


def write_wav(path, pcm):
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(OUT_RATE)
        w.writeframes(pcm.astype("<i2").tobytes())


def read_wav(path):
    with wave.open(str(path), "rb") as w:
        assert w.getframerate() == OUT_RATE and w.getnchannels() == 1
        return np.frombuffer(w.readframes(w.getnframes()), dtype="<i2")


def measure(pcm):
    """Integrated LUFS and sample peak (dBFS) of an int16 48k mono buffer."""
    p = ffmpeg(["-f", "s16le", "-ar", str(OUT_RATE), "-ac", "1", "-i", "pipe:0",
                "-af", "ebur128=peak=true", "-f", "null", "-"], pcm.tobytes()).stderr.decode()
    tail = p[p.rindex("Summary:"):]
    lufs = float(tail.split("I:")[1].split("LUFS")[0])
    tpk = float(tail.split("Peak:")[1].split("dBFS")[0])
    peak = float(np.abs(pcm.astype(np.float32)).max() / 32768)
    return lufs, 20 * np.log10(max(peak, 1e-9)), tpk


def spectral(pcm):
    """Spectral sanity: centroid (Hz), share of energy above 8 kHz, flatness."""
    x = pcm.astype(np.float32) / 32768
    s = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2 + 1e-18
    f = np.fft.rfftfreq(len(x), 1 / OUT_RATE)
    return dict(centroid_hz=float((f * s).sum() / s.sum()),
                hf_share=float(s[f > 8000].sum() / s.sum()),
                flatness=float(np.exp(np.log(s).mean()) / s.mean()))


def make_preview(out, mp3, prefix, picks, gap):
    names = sorted(Path(out).glob(f"{prefix}*-*.wav"))
    ids = []
    for p in names:
        i = p.stem.split("-")[0] + "-" + p.stem.split("-")[1]
        if i not in ids:
            ids.append(i)
    ids.sort()
    pieces = []
    for i in ids:
        cands = sorted(Path(out).glob(f"{i}-*.wav"))
        want = picks.get(i)
        pick = next((c for c in cands if want and c.stem.endswith(f"-t{want}")), cands[0])
        pieces += [read_wav(pick), np.zeros(int(gap * OUT_RATE), dtype="<i2")]
    pcm = np.concatenate(pieces[:-1])
    ffmpeg(["-f", "s16le", "-ar", str(OUT_RATE), "-ac", "1", "-i", "pipe:0",
            "-c:a", "libmp3lame", "-q:a", "2", "-y", str(mp3)], pcm.tobytes())
    return len(pcm) / OUT_RATE


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("tsv"); ap.add_argument("out")
    ap.add_argument("--takes", type=int, default=1, help="takes per line (named -t1, -t2 ...; 1 take = no suffix)")
    ap.add_argument("--seed", type=int, default=0, help="base seed; take seeds are derived deterministically")
    ap.add_argument("--model", default=str(DEFAULT_MODEL))
    ap.add_argument("--only", help="comma-separated ids to render")
    ap.add_argument("--mp3", help="also write an mp3 playing lines with --mp3-prefix in order")
    ap.add_argument("--mp3-prefix", default="09-")
    ap.add_argument("--mp3-pick", default="", help="take per id, e.g. 09-01=2,09-02=1 (default take 1)")
    ap.add_argument("--gap", type=float, default=0.25)
    a = ap.parse_args()

    out = Path(a.out); out.mkdir(parents=True, exist_ok=True)
    rows = [r for r in csv.reader(open(a.tsv, encoding="utf-8"), delimiter="\t") if r and not r[0].startswith("#")]
    only = set(a.only.split(",")) if a.only else None
    rows = [r for r in rows if not only or r[0] in only]

    import mlx.core as mx
    from mlx_audio.tts.utils import load_model
    mx.set_default_device(mx.gpu)
    t0 = time.perf_counter()
    model = load_model(Path(a.model))
    load_s = time.perf_counter() - t0
    # warm-up so first line's compute time is representative
    for _ in model.generate_custom_voice(text="Warm up.", speaker="Aiden", instruct="neutral", **GEN):
        pass

    meta, tot_compute, tot_audio = [], 0.0, 0.0
    for id_, speaker, instruct, text in rows:
        for t in range(1, a.takes + 1):
            seed = (zlib.crc32(f"{id_}/{speaker}/{t}".encode()) + a.seed) & 0x7FFFFFFF
            mx.random.seed(seed)
            s0 = time.perf_counter()
            parts, rate = [], 24000
            for r in model.generate_custom_voice(text=text, speaker=speaker, instruct=instruct, **GEN):
                parts.append(np.asarray(r.audio.astype(mx.float32))); rate = r.sample_rate
            compute = time.perf_counter() - s0
            raw = np.concatenate(parts)
            assert raw.size and np.isfinite(raw).all(), id_
            pcm = loudnorm(trim(raw, rate), rate)
            name = f"{id_}-{speaker}" + (f"-t{t}" if a.takes > 1 else "") + ".wav"
            write_wav(out / name, pcm)
            lufs, peak_db, tpk = measure(pcm)
            dur = len(pcm) / OUT_RATE
            tot_compute += compute; tot_audio += len(raw) / rate
            rec = dict(id=id_, speaker=speaker, take=t, seed=seed, wav=name, text=text, instruct=instruct,
                       duration_s=round(dur, 3), raw_duration_s=round(len(raw) / rate, 3),
                       compute_s=round(compute, 3), lufs=round(lufs, 2), sample_peak_dbfs=round(peak_db, 2),
                       true_peak_dbtp=round(tpk, 2), clipped=bool(np.abs(pcm).max() >= 32767), **spectral(pcm))
            meta.append(rec)
            print(f"{name:24s} {dur:6.2f}s  compute {compute:5.2f}s  {lufs:6.1f} LUFS  peak {peak_db:5.1f} dBFS", flush=True)
    summary = dict(model=a.model, load_s=round(load_s, 2), sample_rate=OUT_RATE, gen_options=GEN,
                   audio_s_per_compute_s=round(tot_audio / tot_compute, 2) if tot_compute else None,
                   lines=meta)
    (out / "lines.json").write_text(json.dumps(summary, indent=2, ensure_ascii=False) + "\n")
    print(f"audio/compute = {summary['audio_s_per_compute_s']}x  (model load {load_s:.1f}s)")
    if a.mp3:
        picks = dict(p.split("=") for p in a.mp3_pick.split(",") if p)
        d = make_preview(out, a.mp3, a.mp3_prefix, picks, a.gap)
        print(f"mp3 {a.mp3} {d:.2f}s")


if __name__ == "__main__":
    main()
