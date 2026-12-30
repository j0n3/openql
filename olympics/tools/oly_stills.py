#!/usr/bin/env python3
"""oly_stills.py - one 1280x720 JPEG still per Olympics event and per zone, from the 1440p takes.

  oly_stills.py OUT_DIR [--inventory /home/j0n3/showcase/olympics/inventory.json] [--only name,name]

Raw game frames (no captions or overlays), scaled with lanczos, JPEG q≈85 lowered until <= 250 KB.
Writes OUT_DIR/<name>.jpg and OUT_DIR/stills.json (name -> take id, take time, what is shown).
Event names are the console names (comp/captions.json, kind "caption"); zones are zone-<id>.
"""
import argparse
import io
import json
import os
import subprocess

from PIL import Image

MAX_BYTES = 250 * 1024

# name: (take id, take seconds, what is shown)
PICKS = {
    # --- the track
    "timetrial": ("02a", 4.0, "time trial: tracking alongside the runner on the straight"),
    "hurdles": ("02b", 1.3, "hurdles: low side tracking as the bot clears the first hurdle"),
    "sprint": ("00c", 4.2, "sprint heat: low dolly along the track with six bots racing"),
    "run": ("02d", 4.0, "200 m: high angle on the east bend"),
    "relay": ("02e", 3.6, "relay: the next runner leaves the start box"),
    # --- the infield
    "longjump": ("03a", 2.2, "long jump: side view, bot in flight over the pit"),
    "padjump": ("03b", 2.0, "pad jump: the long flight off the jump pad"),
    "strafe": ("03c", 2.9, "strafe: Sarge strafe-hopping from standing across the lobby, building speed"),
    "strafejump": ("03d", 3.5, "strafe jump: Sarge in mid-air down the 124 m lane, side tracking"),
    "rjhigh": ("03e", 4.9, "rocket high jump: the rocket goes off at Sarge's feet and he rises straight up"),
    # --- the basement
    "platforms": ("04a", 2.9, "platforms: Sarge on a white platform over the lava, the next ones ahead"),
    "icefall": ("04b", 5.7, "icefall: Sarge with the gauntlet among the other bots on the ice platform"),
    # --- jumps
    "circlejump": ("06a", 1.9, "circle jump: side view, bot mid-jump"),
    "rampjump": ("06b", 3.8, "ramp jump: bot off the ramp edge"),
    "trampoline": ("06c", 5.2, "trampoline: pad to pad"),
    "drop": ("06d", 5.3, "drop tower: crane down with the bot"),
    # --- circuit
    "bhopcurve": ("07a", 7.5, "bunny hop curve from above, bot rounding the hairpin"),
    "slalom": ("07b", 4.0, "slalom: side tracking"),
    "obstacles": ("07c", 3.2, "obstacles: Sarge jumping one of the gaps, side tracking"),
    "teamtrial": ("07d", 4.0, "team trial: two teams of three in the S"),
    # --- rink
    "iceline": ("08a", 4.3, "100 m on ice: side tracking"),
    "icecircuit": ("08b", 3.6, "ice circuit: Sarge sliding round the north hairpin, from above"),
    # --- tower
    "rjlong": ("09a", 1.5, "rocket long jump: side view, bot in flight"),
    "rjdouble": ("09d", 5.4, "rocket double jump: the second rocket bursts on the 48 m wall under Sarge"),
    "pcheight": ("09e", 3.9, "plasma climb height: Sarge climbing the 64 m wall on a column of plasma"),
    "pctime": ("09f", 2.6, "plasma climb time: Sarge climbing the 24 m wall"),
    "pcledges": ("09b", 5.5, "plasma climb up the ledges, crane up with the bot"),
    "gjlong": ("09g", 3.0, "grenade long jump field, venue only (no bot)"),
    "gjplatform": ("09h", 4.4, "grenade platforms: Sarge in the air over the 8 m platform after a grenade jump"),
    "rpcombo": ("09i", 2.5, "rocket and plasma: Sarge rocket-jumping over the striped strip"),
    "rjtunnel": ("09c", 4.0, "rocket tunnel: bot racing to the finish"),
    # --- range (first person: HUD kept, it shows the task)
    "flickrail": ("10a", 7.1, "flick rail POV with HUD: targets round the bay"),
    "lgtrack": ("10b", 5.7, "LG tracking POV with HUD: beam on the moving target"),
    "raildist": ("10c", 9.2, "long range rail POV with HUD"),
    "runrail": ("10e", 5.0, "run and rail: third person chase down the lane"),
    "skeet": ("10g", 3.5, "skeet: wide behind the shooter, two houses"),
    "flyingtarget": ("10h", 7.1, "flying target: a rocket bursts on the target"),
    "rocketmove": ("10i", 4.4, "moving target: a rocket bursts on the rolling ball"),
    # --- slide / tunnel / combined
    "slidelap": ("11a", 5.0, "slide lap: chase into the banked east bend"),
    "tunnelplasma": ("12a", 2.4, "plasma tunnel: bot climbing the striped step"),
    "tunnelrocket": ("12b", 4.0, "rocket tunnel race: ride cam"),
    "tunnelbfg": ("12c", 4.0, "BFG tunnel race: chase"),
    "pentathlon": ("13a", 2.75, "pentathlon intro banner, leg 1/5 (HUD)"),
    # --- zones
    "zone-track": ("02f", 2.5, "wide of the track lanes on the south straight"),
    "zone-infield": ("03a", 4.0, "the infield: long jump runway and pit"),
    "zone-basement": ("04a:v2", 3.0, "the basement: platforms over lava"),   # v2 venue take (the O-51 04a frame repeats the platforms still)
    "zone-park": ("05a", 7.0, "high aerial over the park plots"),
    "zone-jumps": ("06a", 3.1, "jumps: circle jump venue"),
    "zone-circuit": ("07a", 2.0, "circuit: bunny hop curve from high above"),
    "zone-rink": ("08c", 2.5, "rink aerial"),
    "zone-tower": ("09j", 3.0, "wide of the tower and rocket field plot"),
    "zone-range": ("10j", 3.5, "range aerial"),
    "zone-slide": ("11b", 5.0, "high drone over the slide lap"),
    "zone-tunnel": ("12b", 5.5, "the tunnel: rocket race ride cam, bot firing down the tube"),
    "zone-combined": ("13a2", 2.5, "pentathlon TAB board 'Pentathlon 1/5: Long jump' (HUD)"),
}


def grab(path, t):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-ss", f"{t:.3f}", "-i", path, "-frames:v", "1",
                          "-vf", "scale=1280:720:flags=lanczos+accurate_rnd+full_chroma_int:in_color_matrix=bt709",
                          "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], capture_output=True, check=True).stdout
    if len(raw) != 1280 * 720 * 3:
        raise SystemExit(f"{path} @ {t}: got {len(raw)} bytes")
    return Image.frombytes("RGB", (1280, 720), raw)


def save(im, out):
    for q in range(85, 50, -3):
        b = io.BytesIO()
        im.save(b, "JPEG", quality=q, optimize=True, progressive=True)
        if b.tell() <= MAX_BYTES:
            open(out, "wb").write(b.getvalue())
            return q, b.tell()
    raise SystemExit(f"{out}: over {MAX_BYTES} even at q52")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--inventory", default="/home/j0n3/showcase/olympics/inventory.json")
    ap.add_argument("--only")
    a = ap.parse_args()
    takes = json.load(open(a.inventory))["takes"]
    inv = {t["id"]: t for t in takes if not t.get("superseded_by")}  # v3: the O-51 reshoots
    old = [t for t in takes if t.get("superseded_by")]
    os.makedirs(a.out, exist_ok=True)
    only = set(a.only.split(",")) if a.only else None
    meta_path = os.path.join(a.out, "stills.json")
    meta = json.load(open(meta_path)) if os.path.exists(meta_path) else {}
    for name, (tid, t, what) in PICKS.items():
        if only and name not in only:
            continue
        if tid.endswith(":v2"):   # the take an O-51 reshoot superseded
            tk = next(x for x in old if x["id"] == tid[:-3])
            tid = tid[:-3]
        else:
            tk = inv[tid]
        q, n = save(grab(tk["path"], t), os.path.join(a.out, name + ".jpg"))
        meta[name] = {"take": tid, "take_path": tk["path"], "t": t, "event": tk.get("event"),
                      "hud": tk["look"] == "hud", "what": what, "jpeg_quality": q, "bytes": n}
        print(f"{name:14s} {tid:5s} {t:6.2f}  q{q} {n // 1024} KB")
    json.dump(dict(sorted(meta.items())), open(meta_path, "w"), indent=1)


if __name__ == "__main__":
    main()
