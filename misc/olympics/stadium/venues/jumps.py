"""The jump venue (O-30, the movement jumps), the park's middle plot. West
to east, every lane running north from the walk:

  - ramp jump (rampjump): a red runway with a pen behind its start (O-24),
    a concrete ramp up to a 6 m edge, and a sand pit below the edge with a
    white line every metre from it (a wider one every 5 m);
  - circle jump (circlejump): a short red box closed behind by a pen, the
    white take-off line 2 m ahead of the start flag, and a sand pit with
    the same lines;
  - trampolines (trampoline): a red runway with a pen, five jump pads on the
    grass in a row, and a round target of ten painted rings at the end;
  - controlled fall (drop), north of the circle jump: a flat top, then
    eight domes going down northwards, to one side and the other, each
    smaller, their walkable caps yellow (O-59).

The trampoline pads and the drop's domes are their station's gates (the
point on top, standing height; width: half the side, a dome's radius), so the game knows
them from the station file. The numbers are in docs/olympics/BACKLOG.md
(O-30).
"""
import math
import sys

from .kit import *
from .park import PLOTS

PLOT = PLOTS["jump"]
X0, Y0, X1, Y1 = PLOT
LANE_Y = Y0 + 832           # the lanes' back walls; the arrival and its pad stay clear south of it

PIT_STEP = 32               # a line across the pits every metre from the line or edge
PIT_THIN, PIT_WIDE = 2, 6   # line widths; the wide one every 5 m

# ramp jump
RJ_X, RJ_HALF = X0 + 416, 192              # lane centre, half width (the ramp's too)
RJ_RUN = 768                               # back wall to the ramp's foot: 24 m
RJ_RAMP, RJ_RISE = 512, 192                # 16 m long, 6 m high: 20.6 degrees
RJ_PIT = 1920                              # 60 m of sand from the edge
RJ_FOOT = LANE_Y + RJ_RUN
RJ_EDGE = RJ_FOOT + RJ_RAMP

# circle jump
CJ_X, CJ_HALF = X0 + 1088, 128
CJ_START = LANE_Y + START_BACK             # the start flag, 2 m from the back wall
CJ_LINE = CJ_START + 64                    # the take-off line, 2 m further
CJ_PIT = 640                               # 20 m of sand

# trampolines
TR_X, TR_HALF = X0 + 2208, 128
TR_START = LANE_Y + START_BACK
TR_PAD0 = TR_START + 320                   # the first pad's centre, 10 m from the start
TR_PADS, TR_SPACING, TR_PAD = 5, 640, 64   # pads 20 m apart, 4 m square (half 64)
TR_APEX = 256                              # each pad throws 8 m high
# where each pad's throw comes down with no steering, from the next pad's
# centre (the last: from the target's): long, to the side, long, to the
# other side, long and to the side. Long or to the side only, never short:
# steering can brake and drift sideways with any physics, but in VQ3 it
# cannot speed a throw up. The first is longer: runners touch the first
# pad at its near edge, 80 units before its centre.
TR_OFFSETS = [(0, 224), (-160, 0), (0, 176), (160, 0), (96, 192)]
TR_TARGET = TR_PAD0 + TR_PADS * TR_SPACING # the target's centre, 20 m past the last pad
TR_RING, TR_RINGS = 32, 10                 # rings every metre, 10 of them (10 m across)
TR_SLAB = 384                              # the target's paved square, half side
TR_TARGET_PX = 1024                        # O-54: its painted image's side, 0.75 units a texel

# controlled fall (O-59: domes). The top is flat; below it eight domes, each
# a half sphere of brush rings on a white column, down northwards and to one
# side and the other in turn. Only a dome's cap is walkable (within 45
# degrees of its top: 0.71 of the radius, painted yellow); its white sides
# are too steep to stand on, so a landing there slides off. The further from
# the top a landing is, the further the fall and the faster the landing:
# off-centre it hurts. The numbers come from jumpsim.c's drop mode (O-59 in
# docs/olympics/BACKLOG.md).
DR_X = CJ_X                                # the top, north of the circle jump
DR_TOP_HALF = 192                          # the top: 12 m square
DR_TOP_Y = CJ_LINE + CJ_PIT + 256 + DR_TOP_HALF  # the top's centre
DR_SIDES = 16                              # a dome's rings are 16-sided
DR_LATS = [0, 15, 30, 45, 60, 72, 84]      # its rings' edges, degrees up from the equator; flat above 84
DR_WALK_LAT = 45                           # rings from here up are walkable (normal z 0.79 and up): yellow
DR_FALL = 208                              # from a cap's rim to the next dome's top
DR_TOP_FALL = 224                          # from the top to the first dome's top
DR_BOTTOM = 448                            # the last dome's top above the paved floor
DR_RUN = 0.71                              # a cap's rim: this much of the radius from the centre
# each dome: radius, the way to it from the one before (degrees east of
# north) and the flight to its centre: from the rim of the one before (from
# the top's edge for the first)
DR_DOMES = [(128, 20, 240), (120, -35, 176), (112, 35, 176), (104, -40, 168),
            (96, 40, 168), (88, -45, 160), (80, 45, 160), (72, -45, 152)]
DR_LEVELS = len(DR_DOMES)


def _rim_drop(r):
    """How far below its top a dome's walkable cap ends."""
    return r - int(round(r * math.sin(math.radians(DR_WALK_LAT))))


def _cap_z(r):
    """A dome's top above its equator (the flat cap's height)."""
    return int(round(r * math.sin(math.radians(DR_LATS[-1]))))


def drop_layout():
    """The domes, top to bottom: (x, y, top z, radius)."""
    tops = [ZG + DR_BOTTOM]
    for r, _, _ in reversed(DR_DOMES[:-1]):
        tops.insert(0, tops[0] + DR_FALL + _rim_drop(r))
    plats, x, y, rim = [], DR_X, DR_TOP_Y + DR_TOP_HALF, 0
    for (r, way, flight), top in zip(DR_DOMES, tops):
        d = rim + flight
        x, y = x + int(round(d * math.sin(math.radians(way)))), y + int(round(d * math.cos(math.radians(way))))
        plats.append((x, y, top, r))
        rim = DR_RUN * r
    return plats


DR_TOP_Z = drop_layout()[0][2] + DR_TOP_FALL
assert drop_layout()[-1][1] + DR_DOMES[-1][0] + 128 < Y1
assert all(X0 + 64 < x - h and x + h < X1 - 64 for x, _, _, h in drop_layout())
assert all(RJ_X + RJ_HALF + 128 < x - h and x + h + 128 < TR_X - TR_SLAB for x, _, _, h in drop_layout())
assert drop_layout()[0][1] - DR_DOMES[0][0] > DR_TOP_Y + DR_TOP_HALF  # the first dome clear of the top
assert RJ_X + RJ_HALF + 64 < CJ_X - CJ_HALF and CJ_X + CJ_HALF + 64 < TR_X - TR_SLAB
assert TR_X + TR_SLAB + 64 < X1 and RJ_X - RJ_HALF - 64 > X0


def _floor(m, r, tex):
    m.box(r[0], r[1], ZGRASS, r[2], r[3], ZG, tex, detail=True)


def _pit(m, x0, x1, line, length):
    """A sand pit from line north for length, with a white line across it
    every metre (a wider one every 5 m), all flush."""
    ys = [line]
    k = 1
    marks = []
    while PIT_STEP * k < length - PIT_STEP // 2:
        half = (PIT_WIDE if k % 5 == 0 else PIT_THIN) // 2
        y = line + PIT_STEP * k
        marks.append((y - half, y + half))
        k += 1
    y = line
    for a, b in marks:
        _floor(m, (x0, y, x1, a), T["sand"])
        _floor(m, (x0, a, x1, b), T["line"])
        y = b
    _floor(m, (x0, y, x1, line + length), T["sand"])


def _spawns(x, y, yaw=90):
    """Four spawns across the start line, 2 m apart."""
    return [{"x": x + dx, "y": y, "z": ZG + EYE, "yaw": yaw} for dx in (-96, -32, 32, 96)]


def _target(m, cx, cy):
    """The trampoline target: a paved square with ten rings painted on it,
    yellow in the middle, then red and white in turn. O-54: one brush, its
    top one image fitted to the square (TARGET_IMAGE, shaders.py). Until
    O-54 the rings were 161 prisms 1 unit proud: thin slivers, 1 unit
    lightmapped sides and many coplanar tops flickered with dark smears."""
    r = (cx - TR_SLAB, cy - TR_SLAB, cx + TR_SLAB, cy + TR_SLAB)
    m.box(r[0], r[1], ZGRASS, r[2], r[3], ZG, T["plaza"], top=fitted(T["tr_target"], *r), detail=True)


def _pad(m, k, x, y, aim):
    """Trampoline pad k: a jump pad slab flush with the grass's paving
    height and a trigger on it, thrown at aim (x, y) at TR_APEX."""
    m.box(x - TR_PAD, y - TR_PAD, ZGRASS, x + TR_PAD, y + TR_PAD, ZG, T["jumppad"],   # O-60: its one ring centred
          top=fitted(T["jumppad"], x - TR_PAD, y - TR_PAD, x + TR_PAD, y + TR_PAD, JUMPPAD_PX), detail=True)
    trig = []
    m.box(x - TR_PAD, y - TR_PAD, ZG, x + TR_PAD, y + TR_PAD, ZG + 16, T["trigger"], entity=trig)
    name = "tramp_%d" % k
    m.entity("trigger_push", trig, target=name)
    # the throw peaks halfway to where it comes down, TR_APEX above the trigger's middle
    m.entity("target_position", targetname=name,
             origin="%d %d %d" % ((x + aim[0]) // 2, (y + aim[1]) // 2, ZG + 8 + TR_APEX))


def _ring(cx, cy, r, z, sides=DR_SIDES):
    return [(int(round(cx + r * math.cos(2 * math.pi * (i + 0.5) / sides))),
             int(round(cy + r * math.sin(2 * math.pi * (i + 0.5) / sides))), z) for i in range(sides)]


def dome_brushes(cx, cy, top, r):
    """A drop dome whose top is at top: its rings, each one convex brush
    (a 16-sided frustum), and the column under it, as (vertices, faces,
    textures) for MapWriter._brush."""
    ze = top - _cap_z(r)
    n = DR_SIDES
    faces = [(0, 1, 2), (n, n + 1, n + 2)] + [(i, (i + 1) % n, n + i) for i in range(n)]
    out = []
    for a, b in zip(DR_LATS, DR_LATS[1:]):
        lo = _ring(cx, cy, r * math.cos(math.radians(a)), ze + int(round(r * math.sin(math.radians(a)))))
        hi = _ring(cx, cy, r * math.cos(math.radians(b)), ze + int(round(r * math.sin(math.radians(b)))))
        tex = "oly/pad_yellow" if a >= DR_WALK_LAT else T["facade"]
        out.append((lo + hi, faces, [T["facade"], tex] + [tex] * n))
    # the column: half the dome's width, so a slide off the side falls clear
    col = _ring(cx, cy, r // 2, ZGRASS, 8)
    m = 8
    cfaces = [(0, 1, 2), (m, m + 1, m + 2)] + [(i, (i + 1) % m, m + i) for i in range(m)]
    out.append((col + [(x, y, ze) for x, y, _ in col], cfaces, [T["facade"]] * (m + 2)))
    return out


def _drop_build(m):
    """The controlled fall's geometry; returns its station."""
    m.box(DR_X - DR_TOP_HALF, DR_TOP_Y - DR_TOP_HALF, ZGRASS, DR_X + DR_TOP_HALF, DR_TOP_Y + DR_TOP_HALF, DR_TOP_Z,
          T["facade"], top="oly/pad_yellow", detail=True)
    gates = []
    for x, y, top, r in drop_layout():
        for verts, faces, tex in dome_brushes(x, y, top, r):
            m.world.append(m._brush(verts, faces, tex, True))
        gates.append({"x": x, "y": y, "z": top + EYE, "yaw": 90, "width": r})
    return {
        "start": pt(DR_X, DR_TOP_Y + DR_TOP_HALF - 64, DR_TOP_Z, 90), "mark": pt(*drop_layout()[-1][:3], yaw=90),
        "width": DR_TOP_HALF, "gates": gates,
        "spawns": [{"x": DR_X + dx, "y": DR_TOP_Y - 96, "z": DR_TOP_Z + EYE, "yaw": 90} for dx in (-96, -32, 32, 96)]}


def build(m):
    """The venue's geometry, inside PLOT; returns its stations."""
    st = {}

    # ramp jump: runway, ramp, the edge's face, the pit below it
    rx0, rx1 = RJ_X - RJ_HALF, RJ_X + RJ_HALF
    _floor(m, (rx0, LANE_Y, rx1, RJ_FOOT), T["track"])
    _floor(m, (rx0, RJ_FOOT, rx1, RJ_EDGE), T["plaza"])
    m.ramp(rx0, rx1, RJ_FOOT, RJ_EDGE, ZG, ZG + RJ_RISE, T["plaza"], detail=True)
    _pit(m, rx0, rx1, RJ_EDGE, RJ_PIT)
    st["rampjump"] = {
        "start": pt(RJ_X, LANE_Y + START_BACK, ZG, 90), "mark": pt(RJ_X, RJ_EDGE, ZG + RJ_RISE, 90),
        "width": RJ_HALF, "back": START_BACK, "spawns": _spawns(RJ_X, LANE_Y + START_BACK)}

    # circle jump: the start box, the line, the pit
    cx0, cx1 = CJ_X - CJ_HALF, CJ_X + CJ_HALF
    _floor(m, (cx0, LANE_Y, cx1, CJ_LINE - 16), T["track"])
    _floor(m, (cx0, CJ_LINE - 16, cx1, CJ_LINE), T["line"])
    _pit(m, cx0, cx1, CJ_LINE, CJ_PIT)
    st["circlejump"] = {
        "start": pt(CJ_X, CJ_START, ZG, 90), "mark": pt(CJ_X, CJ_LINE, ZG, 90), "width": CJ_HALF,
        "back": START_BACK, "spawns": _spawns(CJ_X, CJ_START)}

    # trampolines: the runway to the first pad, the pads, the target
    tx0, tx1 = TR_X - TR_HALF, TR_X + TR_HALF
    _floor(m, (tx0, LANE_Y, tx1, TR_PAD0 - TR_PAD), T["track"])
    gates = []
    for k in range(TR_PADS):
        y = TR_PAD0 + k * TR_SPACING
        nx, ny = TR_X + TR_OFFSETS[k][0], y + TR_SPACING + TR_OFFSETS[k][1]
        _pad(m, k, TR_X, y, (nx, ny))
        gates.append({"x": TR_X, "y": y, "z": ZG + EYE, "yaw": 90, "width": TR_PAD})
    _target(m, TR_X, TR_TARGET)
    st["trampoline"] = {
        "start": pt(TR_X, TR_START, ZG, 90), "mark": pt(TR_X, TR_TARGET, ZG, 90), "width": TR_HALF,
        "back": START_BACK, "gates": gates, "spawns": _spawns(TR_X, TR_START)}

    # controlled fall: the top, then the domes down to the north (O-59)
    st["drop"] = _drop_build(m)

    # O-24: pens behind the three runways
    for x, half in ((RJ_X, RJ_HALF), (CJ_X, CJ_HALF), (TR_X, TR_HALF)):
        _pen_y(m, LANE_Y, x - half, x + half)
    return st


def _pen_y(m, back, x0, x1):
    """pen() for a lane running north (+y): a wall across the back at y =
    back and a short one up each side, with playerclip above them."""
    for wx0, y0, wx1, y1 in ((x0 - PEN_WALL, back - PEN_WALL, x1 + PEN_WALL, back),
                             (x0 - PEN_WALL, back, x0, back + PEN_SIDE),
                             (x1, back, x1 + PEN_WALL, back + PEN_SIDE)):
        m.box(wx0, y0, ZGRASS, wx1, y1, ZG + PEN_HEIGHT, T["barrier"], detail=True)
        m.box(wx0, y0, ZG + PEN_HEIGHT, wx1, y1, ZG + PEN_CLIP, T["clip"], detail=True)


def plan(rect, text):
    red, sand, white, paved = "#c0503a", "#e3cf98", "#ffffff", "#bdb8ae"
    rect((RJ_X - RJ_HALF, LANE_Y, RJ_X + RJ_HALF, RJ_FOOT), red)
    rect((RJ_X - RJ_HALF, RJ_FOOT, RJ_X + RJ_HALF, RJ_EDGE), paved, None, "#777")
    rect((RJ_X - RJ_HALF, RJ_EDGE, RJ_X + RJ_HALF, RJ_EDGE + RJ_PIT), sand)
    text(RJ_X, LANE_Y - 160, "Rampa")
    rect((CJ_X - CJ_HALF, LANE_Y, CJ_X + CJ_HALF, CJ_LINE), red)
    rect((CJ_X - CJ_HALF, CJ_LINE, CJ_X + CJ_HALF, CJ_LINE + CJ_PIT), sand)
    text(CJ_X, LANE_Y - 160, "Circle jump")
    rect((TR_X - TR_HALF, LANE_Y, TR_X + TR_HALF, TR_PAD0 - TR_PAD), red)
    for k in range(TR_PADS):
        y = TR_PAD0 + k * TR_SPACING
        rect((TR_X - TR_PAD, y - TR_PAD, TR_X + TR_PAD, y + TR_PAD), "#3aa04a")
    rect((TR_X - TR_SLAB, TR_TARGET - TR_SLAB, TR_X + TR_SLAB, TR_TARGET + TR_SLAB), paved)
    for i in range(TR_RINGS, 0, -1):
        r = TR_RING * i
        rect((TR_X - r, TR_TARGET - r, TR_X + r, TR_TARGET + r), "#e8c23a" if i == 1 else red if i % 2 == 0 else white)
    text(TR_X, LANE_Y - 160, "Trampolines")
    rect((DR_X - DR_TOP_HALF, DR_TOP_Y - DR_TOP_HALF, DR_X + DR_TOP_HALF, DR_TOP_Y + DR_TOP_HALF), "#e8c23a", None,
         "#555")
    for x, y, _, r in drop_layout():
        w = int(r * math.cos(math.radians(DR_WALK_LAT)))
        rect((x - r, y - r, x + r, y + r), "#f4f4f0", None, "#555")
        rect((x - w, y - w, x + w, y + w), "#e8c23a")
    text(DR_X + 600, DR_TOP_Y, "Caída controlada")


def write_drop_sim(path):
    """O-59: the controlled fall for jumpsim.c's drop mode: the start, the
    domes (as gates: standing height on top, radius) and every brush as its
    planes (normal, distance; from the same three points the .map has, plus
    the axial bevels q3map2 adds), the top as one box."""
    m = MapWriter()
    st = _drop_build(m)
    out = ["start %d %d %d" % (st["start"]["x"], st["start"]["y"], st["start"]["z"])]
    out += ["gate %d %d %d %d" % (g["x"], g["y"], g["z"], g["width"]) for g in st["gates"]]
    for b in m.world:
        planes = []
        for line in b.splitlines()[1:-1]:
            nums = line.replace("(", " ").replace(")", " ").split()[:9]
            a, bb, c = [[float(v) for v in nums[i:i + 3]] for i in (0, 3, 6)]
            u = [c[i] - a[i] for i in range(3)]
            v = [bb[i] - a[i] for i in range(3)]
            n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
            ln = math.sqrt(sum(x * x for x in n))
            n = [x / ln for x in n]
            planes.append((n, sum(n[i] * a[i] for i in range(3))))
        verts = _brush_verts(planes)
        for ax in range(3):
            for sign in (1, -1):
                n = [0.0, 0.0, 0.0]
                n[ax] = float(sign)
                if not any(abs(p[0][ax] - sign) < 1e-6 for p in planes):
                    planes.append((n, max(sign * v[ax] for v in verts)))
        out.append("brush %d" % len(planes))
        out += ["%.9f %.9f %.9f %.6f" % (n[0], n[1], n[2], d) for n, d in planes]
    with open(path, "w") as f:
        f.write("\n".join(out) + "\n")


def _brush_verts(planes):
    """A convex brush's corners: where three of its planes meet, inside the rest."""
    verts = []
    for i in range(len(planes)):
        for j in range(i + 1, len(planes)):
            for k in range(j + 1, len(planes)):
                (a, da), (b, db), (c, dc) = planes[i], planes[j], planes[k]
                bc = [b[1] * c[2] - b[2] * c[1], b[2] * c[0] - b[0] * c[2], b[0] * c[1] - b[1] * c[0]]
                det = sum(a[x] * bc[x] for x in range(3))
                if abs(det) < 1e-9:
                    continue
                ca = [c[1] * a[2] - c[2] * a[1], c[2] * a[0] - c[0] * a[2], c[0] * a[1] - c[1] * a[0]]
                ab = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
                p = [(da * bc[x] + db * ca[x] + dc * ab[x]) / det for x in range(3)]
                if all(sum(n[x] * p[x] for x in range(3)) <= d + 0.01 for n, d in planes):
                    verts.append(p)
    return verts


if __name__ == "__main__":
    # python3 -m venues.jumps dropsim <file>   (from misc/olympics/stadium)
    if len(sys.argv) == 3 and sys.argv[1] == "dropsim":
        write_drop_sim(sys.argv[2])
