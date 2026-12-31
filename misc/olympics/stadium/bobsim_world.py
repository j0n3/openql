#!/usr/bin/env python3
"""O-57: the bobsleigh's brushes for bobsim.c, as planes.

    python3 bobsim_world.py OUT.txt

Builds venues/bobsleigh.py alone (as gen_stadium.py does in the map) and
writes every brush the player collides with:

    brush <contents> <planes>       contents: solid, clip (playerclip) or lava
    <nx> <ny> <nz> <dist> <slick>   a plane per line, normal out of the brush
    ...
    start|mark <x> <y> <z> <yaw>    the station's points (standing origins)
    width <half width>
    gate <x> <y> <z> <yaw> <width> <height>
    path <x> <y> <z>
    sec <s> <x> <y> <z> <yaw> <bank> <left rim z> <right rim z> <tube>
                                    every cross-section (its floor's centre)

Each face's plane is q3map2's: normal = (c - a) x (b - a) through its three
points. Brushes of triggers and nonsolid marks are left out.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from venues.kit import MapWriter, T  # noqa: E402
from venues import bobsleigh  # noqa: E402

FACE = re.compile(r"\( (-?\d+) (-?\d+) (-?\d+) \) \( (-?\d+) (-?\d+) (-?\d+) \) \( (-?\d+) (-?\d+) (-?\d+) \) (\S+)")
SLICK = {T["ice_slick"], bobsleigh.T_BUMP}
SKIP = {T["trigger"]}


def planes(brush):
    out = []
    for line in brush.splitlines():
        mt = FACE.match(line)
        if not mt:
            continue
        v = [int(k) for k in mt.groups()[:9]]
        a, b, c = v[0:3], v[3:6], v[6:9]
        u = [c[i] - a[i] for i in range(3)]
        w = [b[i] - a[i] for i in range(3)]
        n = [u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]]
        ln = sum(k * k for k in n) ** 0.5
        n = [k / ln for k in n]
        out.append((n, sum(n[i] * a[i] for i in range(3)), mt.group(10)))
    return out


def main(path):
    m = MapWriter()
    st = bobsleigh.build(m)["bobsleigh"]
    lines = []
    statics = [b for cls, _, brushes in m.entities if cls == "func_static" for b in brushes]
    for brush in m.world + statics:  # the chute is func_statics (players collide with them as with the world)
        pl = planes(brush)
        shaders = {p[2] for p in pl}
        if shaders & SKIP:
            continue
        contents = "clip" if T["clip"] in shaders else "lava" if T["lava"] in shaders else "solid"
        lines.append("brush %s %d" % (contents, len(pl)))
        lines += ["%.7f %.7f %.7f %.4f %d" % (n[0], n[1], n[2], d, 1 if s in SLICK else 0) for n, d, s in pl]
    for k in ("start", "mark"):
        lines.append("%s %d %d %d %d" % (k, st[k]["x"], st[k]["y"], st[k]["z"], st[k]["yaw"]))
    lines.append("width %d" % st["width"])
    lines += ["gate %d %d %d %d %d %d" % (g["x"], g["y"], g["z"], g["yaw"], g["width"], g["height"])
              for g in st["gates"]]
    lines += ["path %d %d %d" % tuple(p) for p in st["path"]]
    tube = {id(seg.b) for seg in bobsleigh.SEGMENTS if seg.tube} | {id(seg.a) for seg in bobsleigh.SEGMENTS if seg.tube}
    for s in bobsleigh.STATIONS:
        pts, _ = s.section()
        rl, rr = s.world(*pts[bobsleigh.RIM_L])[2], s.world(*pts[bobsleigh.RIM_R])[2]
        cx, cy, cz = s.world(0, 0)
        lines.append("sec %.1f %.1f %.1f %.1f %.3f %.3f %.1f %.1f %d" % (s.s, cx, cy, cz, s.yaw, s.bank, rl, rr,
                                                                     id(s) in tube))
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote %s: %d brushes" % (path, sum(1 for x in lines if x.startswith("brush"))))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "bobsim_world.txt")
