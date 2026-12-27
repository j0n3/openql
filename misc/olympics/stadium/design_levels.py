#!/usr/bin/env python3
"""Designs the ten colour platform levels from the game's own physics.

Every level starts with the same gap: the shortest one that cannot be
cleared by running at walking speed (320 u/s, no strafing) and jumping at the
very edge of the start ledge. After that each gap is longer than the one
before by a fixed percentage, which is what makes the levels differ:
white +1% per platform, yellow +2%, ... black +10% (256 -> 604 units). Faster
levels also have smaller platforms.

jumpsim (the game's player movement code with a perfect strafe-jumping bot)
gives how far a walker jumps and how far each of ten bunny hops can go at
most; the script checks that a perfect strafe jumper can clear every level.

Writes platform_levels.json next to this script; gen_stadium.py reads it.

    python3 design_levels.py path/to/jumpsim
"""
import json
import os
import subprocess
import sys

COLOURS = [  # name, texture: karate belt order, white to black
    ("white", "common/white"),
    ("yellow", "base_trim/yellow_rustb"),
    ("orange", "ct_cure/plaster_orange"),
    ("green", "ct_silence/green"),
    ("teal", "base_floor/techfloor_teal"),
    ("blue", "ctf/painted_concrete_blue"),
    ("pink", "ctf/supportborder_pink"),
    ("red", "ctf/painted_concrete_red"),
    ("gold", "se_industrial/metal_gold"),
    ("black", "base_trim/black_lacquer"),
]
LEDGE_RUNUP = 112   # spawn at the ledge centre, 128 from its edge; jump 16 before it
LEDGE_EDGE = LEDGE_RUNUP + 16
HALF_BOX = 15       # a player stands on (or lands on) a platform up to 15 units past its edge
PLATFORMS = 10
SLACK = 8           # the check leaves this much room at every landing


def sim(path, *args):
    out = subprocess.run([path] + [str(a) for a in args], check=True, capture_output=True, text=True).stdout.split()
    return [float(v) for v in out[0::3]], [float(v) for v in out[2::3]]


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "jumpsim"
    # walking: one jump at 320 u/s, taking off at the run-up's end
    xs, _ = sim(path, LEDGE_RUNUP, 320, 1)
    walk = xs[0] - LEDGE_RUNUP
    first = int(walk + 2 * HALF_BOX) // 8 * 8 + 8      # the next multiple of 8 above what a walker clears
    # a perfect strafe jumper: the longest hop for each jump from the ledge
    xs, speeds = sim(path, LEDGE_RUNUP, 10000, PLATFORMS)
    hops = [xs[0] - LEDGE_RUNUP] + [xs[i] - xs[i - 1] for i in range(1, len(xs))]
    print("walker clears %.0f units; first gap %d; perfect hops %s" % (walk + 2 * HALF_BOX, first,
                                                                     " ".join("%.0f" % h for h in hops)))
    levels = []
    for k, (name, texture) in enumerate(COLOURS):
        growth = 0.01 * (k + 1)
        size = int(round((128 - 64 * k / 9) / 8.0)) * 8   # 128 .. 64 units
        gaps = [int(round(first * (1 + growth) ** i)) for i in range(PLATFORMS)]
        near, centres = LEDGE_EDGE, []
        for g in gaps:
            near += g
            centres.append(near + size // 2)
            near += size
        # can a perfect strafe jumper make it? land as far on each platform as it can
        p = LEDGE_EDGE + HALF_BOX - SLACK
        for i, c in enumerate(centres):
            lo, hi = c - size // 2 - HALF_BOX + SLACK, c + size // 2 + HALF_BOX - SLACK
            p = min(p + hops[i], hi)
            assert p >= lo, "level %d (%s): platform %d out of reach" % (k + 1, name, i + 1)
        # speed needed for the longest gap (hop length grows with speed, ~0.69 s in the air)
        speed = int(round(max(320, (gaps[-1] - 2 * HALF_BOX) * 320 / walk)))
        levels.append({"level": k + 1, "name": name, "texture": texture, "growth": growth, "speed": speed,
                       "size": size, "centres": centres,
                       "gaps": gaps})
        print("level %2d %-6s +%2d%%  ~%3d u/s  platform %3d  gaps %s" % (k + 1, name, k + 1, speed, size,
                                                                      " ".join("%3d" % g for g in gaps)))
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "platform_levels.json")
    with open(path, "w") as f:
        json.dump(levels, f, indent=1)
    print("wrote", path)


if __name__ == "__main__":
    main()
