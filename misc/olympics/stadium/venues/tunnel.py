"""O-45: the weapon tunnel, a closed ring tunnel under the slide lap
(slide.py), round the whole stadium underground. Three races of one lap
each use it, a weapon each: plasma, rocket and BFG (g_oly_ev_weapon.c).

The tunnel follows the slide track's oval (the bowl's rings: the points at
a distance r from the segment (-HALF_STRAIGHT, 0)-(HALF_STRAIGHT, 0)) right
under it, at the same radii: 20 m wide (TN_IN to TN_OUT) and 16 m high
(TN_H). It lies below the map's hull, under the basement's floor (ZB), so
it shares no space with the basement or anything else underground: its own
shell (floor, ceiling and both walls, structural brushes) seals it, and the
lobby's teleporter is the only way in.

    - one lap runs anticlockwise like the slide lap: east down the south
      straight, round the east bend, west along the north straight, round
      the west bend and back east to the finish
    - four raised sections, one on each straight and one round the apex of
      each bend: a 4 m step up (RAISE) across the whole width, 40 to 84 m
      along, and a drop back down. A jump alone does not get up a step:
      plasma climb its face, or rocket or BFG jump onto it
    - on the south straight, the start: a concrete start box (back 3 m)
      behind the start line, and the run-off behind it where finishers
      stop; the finish line is just before the run-off, as on the slide lap
    - gates (checkpoints) round the lap, in order, forwards, each across the
      whole tunnel and its whole height
    - a row of lamps down the middle of the ceiling (point lights, each
      under a fullbright panel), caution stripes on the step faces, plain
      light metal walls (O-60) and a diamond plate floor
    - a teleporter pad in the lobby to the start box, and one back in a bay
      off the outer wall by the run-off
"""
import math

from .kit import *
from . import bowl, slide
from .circuit import gate

L = bowl.HALF_STRAIGHT
TN_IN, TN_OUT = slide.SL_IN, slide.SL_OUT   # 20 m wide, right under the slide track
TN_W = TN_OUT - TN_IN
TN_RC = (TN_IN + TN_OUT) // 2
TN_H = 512                    # 16 m from the floor to the ceiling
SHELL = 32                    # walls, floor and ceiling
TZ = ZB - 64 - SHELL - TN_H   # the floor: the ceiling's top meets the hull's floor (kit.ZB - bowl.WALL)
RAISE = 128                   # the raised sections, 4 m over the floor
CURVE_SEGS = 24               # per bend (7.5 degrees each)
BEND_RAISED = range(10, 14)   # the segments of each bend that are raised: 75 to 105 degrees round it
RAISED_S = (256, 1536)        # the south straight's raised section (x), 40 m
RAISED_N = (-640, 640)        # the north straight's

START_X = slide.START_X       # the start line on the south straight, facing east
RUNOFF = 384                  # 12 m of concrete behind the start box
MAT_X0 = START_X - TRACK_BACK - RUNOFF
MARK_X = MAT_X0 - 16          # the finish line: a player's box reaches the run-off as it crosses
LINE = 16
BAY = (-1408, -1248)          # the bay with the pad back to the lobby, off the outer wall (x)
BAY_D = 224
GATE_H = 512                  # gates count this far above and below their centre: the whole height
LIGHT_STEP = 576              # a lamp every 18 m along the centre line
LIGHT = 3000
LOBBY_PAD = (-3776, 896)      # with park.py's lobby pads, beyond the slide lap's

assert TZ + TN_H + SHELL == ZB - 64
assert MARK_X > -L and RAISED_S[0] > START_X + 512 and MAT_X0 < BAY[0] - SHELL and BAY[1] + SHELL < START_X


def stations_round():
    """The lap's stations in order: (centre x, normal x, normal y). A point
    of ring r is (cx + r*nx, r*ny). The south straight first, from the west
    bend's end; the straights are cut where their floor changes."""
    s = [(x, 0.0, -1.0) for x in (-L, MARK_X, MAT_X0, START_X, RAISED_S[0], RAISED_S[1])]
    for k in range(CURVE_SEGS):
        a = math.radians(-90 + 180 * k / CURVE_SEGS)
        s.append((L, math.cos(a), math.sin(a)))
    s += [(x, 0.0, 1.0) for x in (L, RAISED_N[1], RAISED_N[0])]
    for k in range(CURVE_SEGS):
        a = math.radians(90 + 180 * k / CURVE_SEGS)
        s.append((-L, math.cos(a), math.sin(a)))
    return s


STATIONS = stations_round()


def at(smp, r):
    return (smp[0] + r * smp[1], r * smp[2])


def band(s0, s1, r0, r1):
    return [at(s0, r0), at(s1, r0), at(s1, r1), at(s0, r1)]


def segment_kind(k):
    """Segment k (from station k to k+1): its floor's height over TZ and its
    floor texture."""
    s0, s1 = STATIONS[k], STATIONS[(k + 1) % len(STATIONS)]
    if s0[2] == s1[2] == -1.0:       # the south straight, west to east
        x0 = s0[0]
        if MAT_X0 <= x0 < START_X:
            return 0, T["apron"]
        if x0 == RAISED_S[0]:
            return RAISE, T["tunnel_top"]
        return 0, T["tunnel_floor"]
    if s0[2] == s1[2] == 1.0:        # the north straight, east to west
        return (RAISE, T["tunnel_top"]) if s0[0] == RAISED_N[1] else (0, T["tunnel_floor"])
    j = (k - 6) % (CURVE_SEGS + 3)   # a bend's segment: 6 stations on the south straight, 3 on the north one
    return (RAISE, T["tunnel_top"]) if j in BEND_RAISED else (0, T["tunnel_floor"])


def _segments():
    for k in range(len(STATIONS)):
        yield k, STATIONS[k], STATIONS[(k + 1) % len(STATIONS)]


def build(m):
    """The tunnel's shell, its raised sections, lamps, the start and finish
    marks, the bay and the pads; returns the station."""
    for k, s0, s1 in _segments():
        h, tex = segment_kind(k)
        # the shell, structural: it seals the tunnel
        foot = band(s0, s1, TN_IN - SHELL, TN_OUT + SHELL)
        m.prism(foot, TZ - SHELL, TZ, T["tunnel_floor"], top=tex, detail=False)
        m.prism(foot, TZ + TN_H, TZ + TN_H + SHELL, T["tunnel_ceiling"], detail=False)
        m.prism(band(s0, s1, TN_IN - SHELL, TN_IN), TZ, TZ + TN_H, T["tunnel_wall"], detail=False)
        if not (s0[2] == s1[2] == -1.0 and s0[0] == MAT_X0):   # the bay opens off this one
            m.prism(band(s0, s1, TN_OUT, TN_OUT + SHELL), TZ, TZ + TN_H, T["tunnel_wall"], detail=False)
        if h:
            m.prism(band(s0, s1, TN_IN, TN_OUT), TZ, TZ + h, T["tunnel_step"], top=tex)

    # the start and finish lines, white strips lying on the floor
    for x in (MARK_X - LINE // 2, START_X):
        m.box(x, -TN_OUT, TZ, x + LINE, -TN_IN, TZ + 1, T["slide_edge_mark"], detail=True)

    # the bay off the outer wall, by the run-off, with the pad back to the lobby
    by0 = -TN_OUT - BAY_D
    m.box(BAY[0] - SHELL, by0 - SHELL, TZ - SHELL, BAY[1] + SHELL, -TN_OUT, TZ, T["tunnel_floor"], top=T["apron"])
    m.box(BAY[0] - SHELL, by0 - SHELL, TZ + TN_H, BAY[1] + SHELL, -TN_OUT, TZ + TN_H + SHELL, T["tunnel_ceiling"])
    m.box(BAY[0] - SHELL, by0 - SHELL, TZ, BAY[1] + SHELL, by0, TZ + TN_H, T["tunnel_wall"])
    for x0, x1 in ((MAT_X0, BAY[0] - SHELL), (BAY[1] + SHELL, START_X)):  # the outer wall of that segment, round the bay
        m.box(x0, -TN_OUT - SHELL, TZ, x1, -TN_OUT, TZ + TN_H, T["tunnel_wall"])
    for x0, x1 in ((BAY[0] - SHELL, BAY[0]), (BAY[1], BAY[1] + SHELL)):
        m.box(x0, by0, TZ, x1, -TN_OUT, TZ + TN_H, T["tunnel_wall"])
    _pad(m, (BAY[0] + BAY[1]) // 2, by0 + 96, TZ, "park_lobby")

    # lamps down the middle of the ceiling
    for x, y in _lamp_points():
        m.box(x - 32, y - 32, TZ + TN_H - 8, x + 32, y + 32, TZ + TN_H, T["tunnel_lamp"], detail=True)
        m.entity("light", origin="%d %d %d" % (x, y, TZ + TN_H - 64), light=str(LIGHT))
    for x in (START_X, MARK_X):  # and over the start and finish lines
        m.entity("light", origin="%d %d %d" % (x, -TN_RC, TZ + 160), light="600")

    # the lobby's pad to the start box
    m.entity("misc_teleporter_dest", targetname="tunnel_start",
             origin="%d %d %d" % (START_X - 48, -TN_RC, TZ + 40), angle="0")
    _pad(m, LOBBY_PAD[0], LOBBY_PAD[1], ZG, "tunnel_start")

    return {"tunnelrocket": {"start": pt(START_X, -TN_RC, TZ, yaw=0), "mark": pt(MARK_X, -TN_RC, TZ, yaw=0),
                             "width": TN_W // 2 - 16, "back": TRACK_BACK, "gates": gates()}}


def _lamp_points():
    """Points on the centre line every LIGHT_STEP or so, segment by segment."""
    out = []
    for k, s0, s1 in _segments():
        a, b = at(s0, TN_RC), at(s1, TN_RC)
        n = max(1, int(round(math.hypot(b[0] - a[0], b[1] - a[1]) / LIGHT_STEP)))
        for i in range(n):
            p = lerp(a, b, (i + 0.5) / n)
            out.append((int(round(p[0])), int(round(p[1]))))
    return out


def _pad(m, x, y, z, target):
    """A teleporter pad like the park's (park._pad), in the tunnel's colour."""
    h = 48
    m.box(x - h, y - h, z - 8, x + h, y + h, z + 4, "oly/pad_tunnel", detail=True)
    trig = []
    m.box(x - h, y - h, z + 4, x + h, y + h, z + 68, T["trigger"], entity=trig)
    m.entity("trigger_teleport", trig, target=target)


def gates():
    """The checkpoints in lap order, as on the slide lap: two on the south
    straight, one each 22.5 degrees round the east bend, three on the north
    straight, one each 22.5 degrees round the west bend. Each spans the whole
    tunnel, so nobody in it goes wide of one."""
    half = TN_W // 2
    z = TZ + RAISE
    g = [gate(x, -TN_RC, 0, half, z=z, height=GATE_H) for x in (0, 1152)]

    def bend(cx, a0):
        out = []
        for k in range(1, 9):
            a = math.radians(a0 + 22.5 * k)
            out.append(gate(int(round(cx + TN_RC * math.cos(a))), int(round(TN_RC * math.sin(a))),
                            (a0 + 22.5 * k + 90) % 360, half, z=z, height=GATE_H))
        return out

    g += bend(L, -90)
    g += [gate(x, TN_RC, 180, half, z=z, height=GATE_H) for x in (1152, 0, -1152)]
    g += bend(-L, 90)
    return g


def length():
    """The lap from the start line to the finish, along the centre line (units)."""
    return 4 * L + 2 * math.pi * TN_RC - (START_X - MARK_X)


def plan(rect, text):
    """Under the slide lap on the ground floor's plan: only the pad and a label."""
    text(0, -TN_RC + 900, "Túnel de armas (O-45), %d m bajo tierra" % ((ZG - TZ) // 32))
    rect((LOBBY_PAD[0] - 48, LOBBY_PAD[1] - 48, LOBBY_PAD[0] + 48, LOBBY_PAD[1] + 48), "#d08a3a", None, "#333")
