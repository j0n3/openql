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
  - controlled fall (drop), north of the circle jump: a tower of nine
    columns going down northwards, a smaller platform each, yellow on top.

The trampoline pads and the drop's platforms are their station's gates (the
point on top, standing height; width: half the side), so the game knows
them from the station file. The numbers are in docs/olympics/BACKLOG.md
(O-30).
"""
import math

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

# controlled fall
DR_X = CJ_X                                # north of the circle jump
DR_STEP = 224                              # 7 m down each level
DR_LEVELS = 8
DR_TOP_HALF = 192                          # the top: 12 m square
DR_HALVES = [160, 128, 112, 96, 80, 64, 48, 32]       # each platform's half side
DR_GAPS = [64, 80, 96, 112, 128, 144, 160, 176]       # from one platform's north edge to the next's south edge
DR_SHIFTS = [-96, 96, -112, 112, -128, 128, -144, 144]  # sideways, centre to centre
DR_BOTTOM = 2 * DR_STEP                    # the lowest platform's top above the paved floor
DR_TOP_Y = CJ_LINE + CJ_PIT + 256 + DR_TOP_HALF  # the top's centre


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


def _ring_poly(r0, r1, k, n=16):
    """Piece k of n of the ring between radii r0 and r1 (a convex quad)."""
    a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
    return [(r0 * math.cos(a0), r0 * math.sin(a0)), (r1 * math.cos(a0), r1 * math.sin(a0)),
            (r1 * math.cos(a1), r1 * math.sin(a1)), (r0 * math.cos(a1), r0 * math.sin(a1))]


def _target(m, cx, cy):
    """The trampoline target: a paved square with ten rings painted on it,
    1 unit proud, yellow in the middle, then red and white in turn."""
    _floor(m, (cx - TR_SLAB, cy - TR_SLAB, cx + TR_SLAB, cy + TR_SLAB), T["plaza"])
    tex = ["oly/pad_yellow"] + [T["track"] if i % 2 else T["line"] for i in range(1, TR_RINGS)]
    n = 16
    # the polygons' sides sit inside the circle: push them out so each ring's
    # middle radius is right
    s = 1 / math.cos(math.pi / n)
    m.prism([(cx + TR_RING * s * math.cos(2 * math.pi * k / n), cy + TR_RING * s * math.sin(2 * math.pi * k / n))
             for k in range(n)], ZG, ZG + 1, tex[0])
    for i in range(1, TR_RINGS):
        for k in range(n):
            m.prism([(cx + x, cy + y) for x, y in _ring_poly(TR_RING * i * s, TR_RING * (i + 1) * s, k, n)],
                    ZG, ZG + 1, tex[i])


def _pad(m, k, x, y, aim):
    """Trampoline pad k: a jump pad slab flush with the grass's paving
    height and a trigger on it, thrown at aim (x, y) at TR_APEX."""
    m.box(x - TR_PAD, y - TR_PAD, ZGRASS, x + TR_PAD, y + TR_PAD, ZG, T["jumppad"], detail=True)
    trig = []
    m.box(x - TR_PAD, y - TR_PAD, ZG, x + TR_PAD, y + TR_PAD, ZG + 16, T["trigger"], entity=trig)
    name = "tramp_%d" % k
    m.entity("trigger_push", trig, target=name)
    # the throw peaks halfway to where it comes down, TR_APEX above the trigger's middle
    m.entity("target_position", targetname=name,
             origin="%d %d %d" % ((x + aim[0]) // 2, (y + aim[1]) // 2, ZG + 8 + TR_APEX))


def _drop_x():
    """Each platform's centre x: shifted sideways from the one before."""
    xs, x = [], DR_X
    for k in range(DR_LEVELS):
        x += DR_SHIFTS[k]
        xs.append(x)
    return xs


def drop_layout():
    xs = _drop_x()
    plats, y, half = [], DR_TOP_Y, DR_TOP_HALF
    for k in range(DR_LEVELS):
        y += half + DR_GAPS[k] + DR_HALVES[k]
        half = DR_HALVES[k]
        plats.append((xs[k], y, ZG + DR_BOTTOM + DR_STEP * (DR_LEVELS - 1 - k), half))
    return plats


DR_TOP_Z = ZG + DR_BOTTOM + DR_STEP * DR_LEVELS
assert drop_layout()[-1][1] + DR_HALVES[-1] + 128 < Y1
assert all(X0 + 64 < x - h and x + h < X1 - 64 for x, _, _, h in drop_layout())
assert all(RJ_X + RJ_HALF + 128 < x - h and x + h + 128 < TR_X - TR_SLAB for x, _, _, h in drop_layout())
assert RJ_X + RJ_HALF + 64 < CJ_X - CJ_HALF and CJ_X + CJ_HALF + 64 < TR_X - TR_SLAB
assert TR_X + TR_SLAB + 64 < X1 and RJ_X - RJ_HALF - 64 > X0


def _column(m, x, y, half, top):
    """A drop platform: a white column from the grass, yellow on top."""
    m.box(x - half, y - half, ZGRASS, x + half, y + half, top, T["facade"], top="oly/pad_yellow", detail=True)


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

    # controlled fall: the top, then the platforms down to the north
    _column(m, DR_X, DR_TOP_Y, DR_TOP_HALF, DR_TOP_Z)
    gates = []
    for x, y, top, half in drop_layout():
        _column(m, x, y, half, top)
        gates.append({"x": x, "y": y, "z": top + EYE, "yaw": 90, "width": half})
    st["drop"] = {
        "start": pt(DR_X, DR_TOP_Y + DR_TOP_HALF - 64, DR_TOP_Z, 90), "mark": pt(*drop_layout()[-1][:3], yaw=90),
        "width": DR_TOP_HALF, "gates": gates,
        "spawns": [{"x": DR_X + dx, "y": DR_TOP_Y - 96, "z": DR_TOP_Z + EYE, "yaw": 90} for dx in (-96, -32, 32, 96)]}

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
    for x, y, _, half in drop_layout():
        rect((x - half, y - half, x + half, y + half), "#e8c23a", None, "#555")
    text(DR_X + 600, DR_TOP_Y, "Caída controlada")
