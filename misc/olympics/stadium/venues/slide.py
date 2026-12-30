"""O-44: the slide lap, a closed slide track round the outside of the
stadium, on the plaza between the facade and the map's sky walls.

The floor is slick (surfaceparm slick): no friction, so players build
speed by strafing while they slide along the floor, without jumping. O-44b:
a slide floor, not ice. On plain slick the ground accelerates only as the
air does (1), which felt like ice; the slide lap's round sets
pmove_SlickAccel 4 up to 2000 u/s (the game, olyEvent_t.slickAccel), so on
this track strafing gains speed fast, as on slide race maps. (slidesim.c,
the game's own pmove: from 320 u/s, strafing reaches 1583 u/s in 3 s and
2007 in 5 s under VQ3 and CPM alike; holding forward alone stays at 320.)
The ice events keep plain slick: the setting is the round's, not the
surface's.

The track follows the bowl's own oval (every ring is the set of points at a
distance r from the segment (-HALF_STRAIGHT, 0)-(HALF_STRAIGHT, 0)), 20 m
wide from SL_IN to SL_OUT: two 144 m straights and two wide bends (radius
150 to 170 m). One lap runs anticlockwise, like the stadium's races: east
down the south straight, round the east bend, west along the north
straight, round the west bend and back east to the finish.

    - the floor is textures/oly/slick (shaders.py): a smooth charcoal track
      with four lanes in yellow lines, white edge lines, and rows of yellow
      chevrons on the straights pointing the way round; every mark is slick
      too, so nothing on the track brakes a slide
    - the bends are banked: the outer edge rises BANK over the track's
      width, eased in and out over BANK_EASE segments on a cosine, so a fast
      slide rides up the bank instead of into the wall, and no crease throws
      anyone in the air. Nothing on the lap is a ramp to jump from
    - a low inner wall, a higher outer wall and playerclip above both: no way
      off the track and no shortcut
    - on the south straight, the start: a concrete start box (back 3 m,
      grip, so players can stand still) behind the start line, and in front
      of it a concrete run-off where finishers stop. The finish line is just
      before the run-off, so a lap is the whole loop but those 15 m; the
      racing part is slick from end to end
    - gates (checkpoints) round the lap: every one must be crossed, in order,
      forwards (the game's course rules, g_oly_generic.c)
    - a teleporter pad in the lobby to the start box, and one back in a bay
      off the outer wall by the run-off

The bowl's floodlight towers stood on the diagonals at R_WALL + 512, on this
ring; bowl.FLOOD_D now puts them outside it.
"""
import math

from .kit import *
from . import bowl
from .circuit import gate, pave

L = bowl.HALF_STRAIGHT
SL_IN = bowl.R_WALL + 160     # the track's inner edge: clear of the facade's pilasters (R_WALL + 48)
SL_W = 640                    # 20 m wide: four 5 m lanes
SL_OUT = SL_IN + SL_W
SL_RC = SL_IN + SL_W // 2     # the centre line
SL_WALL = 16
INNER_H = 64                  # the inner wall, above the floor
OUTER_H = 96                  # the outer wall, above the floor's outer edge
CLIP_H = 768                  # playerclip above the walls, this high over the floor
BANK = 352                    # the bends' outer edge, above the inner (about 29 degrees, normal z 0.88)
CURVE_SEGS = 32               # per bend (5.6 degrees each)
BANK_EASE = 8                 # segments to ease the bank in and out

LANES = 4
EDGE = 8                      # the white edge lines, flush, inside each wall
LANE_LINE = 8                 # the yellow lines between lanes
MARK_LIFT = 1                 # the bends' lines: strips this thick on the floor's plane (O-46)
CHEVRON = 64                  # a row of chevrons is one tile of the chevron image deep (128 px at scale 0.5)
CHEVRON_ROWS_S = (-256, -192, 1536, 1600)          # rows' west edges (x), two rows at a time; clear of the start
CHEVRON_ROWS_N = (1536, 1600, -256, -192, -2048, -1984)  # the north straight

START_X = -1024               # the start line on the south straight, facing east
RUNOFF = 384                  # 12 m of grip in front of the start box
MAT_X0 = START_X - TRACK_BACK - RUNOFF
MARK_X = MAT_X0 - 16          # the finish line: a player's box reaches the run-off as it crosses
LINE = 16                     # the start and finish lines
BAY = (-1408, -1248)          # the bay with the pad back to the lobby, off the outer wall (x)
BAY_D = 224                   # its depth
GATE_H = 512                  # gates count this far above and below their centre (the banks)
LOBBY_PAD = (-3776, 672)      # with park.py's lobby pads, below the ice one

assert bowl.HY0 + 256 < -(SL_OUT + SL_WALL + BAY_D) and L + SL_OUT + SL_WALL + 256 < bowl.HX1
assert SL_IN % CHEVRON == 0 and SL_OUT % CHEVRON == 0  # whole chevrons across the track


def bank_at(seg):
    """The outer edge's height seg segments into a bend (0 .. CURVE_SEGS,
    fractions too): a cosine ease in and out over BANK_EASE, full between."""
    t = min(1.0, max(0.0, min(seg, CURVE_SEGS - seg) / BANK_EASE))
    return BANK * (1 - math.cos(math.pi * t)) / 2


def ring_samples():
    """Stations round the lap, in its order: (centre x, normal x, normal y,
    bank). A point of ring r is (cx + r*nx, r*ny); bank is the outer edge's
    height. The south straight comes first, from the west bend's end; each
    straight is a single segment (the floor's marks are cut by pave())."""
    s = [(-L, 0.0, -1.0, 0), (L, 0.0, -1.0, 0)]
    for side, a0 in ((L, -90), (-L, 90)):
        for k in range(1, CURVE_SEGS + 1):
            a = math.radians(a0 + 180 * k / CURVE_SEGS)
            s.append((side, math.cos(a), math.sin(a), int(round(bank_at(k)))))
        if side == L:
            s.append((-L, 0.0, 1.0, 0))   # the north straight's west end (its east end closed the bend)
    return s[:-1]                         # the west bend's last station is the first one


SAMPLES = ring_samples()


def at(smp, r):
    return (smp[0] + r * smp[1], r * smp[2])


def ring(r):
    return [at(s, r) for s in SAMPLES]


def bands():
    """The floor across the track, inside out: (r0, r1, texture). White edge
    lines, four lanes, yellow lines between them."""
    out, r = [(SL_IN, SL_IN + EDGE, T["slide_edge"])], SL_IN + EDGE
    lane = SL_W // LANES
    for k in range(1, LANES):
        c = SL_IN + k * lane
        out += [(r, c - LANE_LINE // 2, T["slide"]), (c - LANE_LINE // 2, c + LANE_LINE // 2, T["slide_lane"])]
        r = c + LANE_LINE // 2
    return out + [(r, SL_OUT - EDGE, T["slide"]), (SL_OUT - EDGE, SL_OUT, T["slide_edge"])]


def _bend_floor(m, s0, s1):
    """One segment of a bend: the floor from SL_IN (at ZG) up to the bank at
    SL_OUT, one flat quad, or two triangles where the bank changes so each
    top is flat. Its lines lie on it as nonsolid strips MARK_LIFT thick
    (marks cut into the floor would split it into nine bands, and every band
    where the bank changes into two triangles: twice the bot file's compile).
    O-46: each strip lies on the floor's own plane (m.slab), cut by the
    triangles' diagonal where there are two: a strip with its own rounded
    corner heights sank up to 17 u under a twisted segment's triangles, and
    the lines broke into dashes."""
    a0, a1, b1, b0 = at(s0, SL_IN), at(s1, SL_IN), at(s1, SL_OUT), at(s0, SL_OUT)
    z = [ZG, ZG, ZG + s1[3], ZG + s0[3]]
    v = [(int(round(x)), int(round(y)), h) for (x, y), h in zip((a0, a1, b1, b0), z)]
    if s0[3] == s1[3]:
        m.prism([a0, a1, b1, b0], ZGRASS, z, T["apron"], top=T["slide"])
        tops = [(v[0], v[1], v[2]), None]
    else:
        m.prism([a0, a1, b1], ZGRASS, z[:3], T["apron"], top=T["slide"])
        m.prism([a0, b1, b0], ZGRASS, [z[0], z[2], z[3]], T["apron"], top=T["slide"])
        tops = [(v[0], v[1], v[2]), (v[0], v[2], v[3])]
    for ra, rb, tex in bands():
        if tex == T["slide"]:
            continue
        mark = T["slide_lane_mark"] if tex == T["slide_lane"] else T["slide_edge_mark"]
        poly = _band(s0, s1, ra, rb)
        if tops[1] is None:
            m.slab(poly, [], tops[0], MARK_LIFT, mark)
        else:  # each triangle's part, cut along the diagonal a0-b1
            m.slab(poly, [(a0, b1, a1)], tops[0], MARK_LIFT, mark)
            m.slab(poly, [(a0, b1, b0)], tops[1], MARK_LIFT, mark)


def _band(s0, s1, ra, rb):
    return [at(s0, ra), at(s1, ra), at(s1, rb), at(s0, rb)]


def _straight_marks(y0, y1, inner_y, rows, chevron):
    """A straight's floor marks (y0 < y1, inner_y the stadium side): the
    chevron rows across it, the lane and edge lines along it."""
    marks = [((x, y0, x + CHEVRON, y1), chevron) for x in rows]
    sign = 1 if inner_y == y0 else -1
    for ra, rb, tex in bands():
        if tex == T["slide"]:
            continue
        ya, yb = inner_y + sign * (ra - SL_IN), inner_y + sign * (rb - SL_IN)
        marks.append(((-L, min(ya, yb), L, max(ya, yb)), tex))
    return marks


def build(m):
    """The track, its walls, the start and finish, the bay and the pads;
    returns the station."""
    # the bends (every segment that is not a straight)
    for k in range(len(SAMPLES)):
        s0, s1 = SAMPLES[k], SAMPLES[(k + 1) % len(SAMPLES)]
        if s0[2] == s1[2] and abs(s0[2]) == 1.0:
            continue  # a straight: below
        _bend_floor(m, s0, s1)
        top = ZG + max(s0[3], s1[3])
        for poly, h in ((_band(s0, s1, SL_IN - SL_WALL, SL_IN), ZG + INNER_H),
                        (_band(s0, s1, SL_OUT, SL_OUT + SL_WALL), top + OUTER_H)):
            m.prism(poly, ZGRASS, h, T["barrier"], top=T["facade"])
            m.prism(poly, h, h + CLIP_H - OUTER_H, T["clip"])

    # the south straight: the start and finish lines and the concrete
    # run-off and start box first (they win over the lane lines)
    sy0, sy1 = -SL_OUT, -SL_IN
    marks = [((MARK_X - LINE // 2, sy0, MARK_X + LINE // 2, sy1), T["slide_edge"]),
             ((MAT_X0, sy0, START_X, sy1), T["apron"]),
             ((START_X, sy0, START_X + LINE, sy1), T["slide_edge"])]
    pave(m, (-L, sy0, L, sy1), marks + _straight_marks(sy0, sy1, sy1, CHEVRON_ROWS_S, T["slide_chev_e"]), T["slide"])
    # the north straight
    ny0, ny1 = SL_IN, SL_OUT
    pave(m, (-L, ny0, L, ny1), _straight_marks(ny0, ny1, ny0, CHEVRON_ROWS_N, T["slide_chev_w"]), T["slide"])

    # the straights' walls; the south outer wall is open at the bay
    walls = [((-L, sy1, L, sy1 + SL_WALL), INNER_H), ((-L, ny0 - SL_WALL, L, ny0), INNER_H),
             ((-L, ny1, L, ny1 + SL_WALL), OUTER_H),
             ((-L, sy0 - SL_WALL, BAY[0], sy0), OUTER_H), ((BAY[1], sy0 - SL_WALL, L, sy0), OUTER_H)]
    # the bay off the outer wall, with the pad back to the lobby
    by0 = sy0 - BAY_D
    m.box(BAY[0], by0, ZGRASS, BAY[1], sy0, ZG, T["apron"], detail=True)
    walls += [((BAY[0] - SL_WALL, by0 - SL_WALL, BAY[1] + SL_WALL, by0), OUTER_H),
              ((BAY[0] - SL_WALL, by0, BAY[0], sy0 - SL_WALL), OUTER_H),
              ((BAY[1], by0, BAY[1] + SL_WALL, sy0 - SL_WALL), OUTER_H)]
    for (x0, y0, x1, y1), h in walls:
        m.box(x0, y0, ZGRASS, x1, y1, ZG + h, T["barrier"], top=T["facade"], detail=True)
        m.box(x0, y0, ZG + h, x1, y1, ZG + CLIP_H, T["clip"], detail=True)
    _pad(m, (BAY[0] + BAY[1]) // 2, by0 + 96, "park_lobby")

    # the lobby's pad to the start box
    m.entity("misc_teleporter_dest", targetname="slide_lap", origin="%d %d %d" % (START_X - 48, -SL_RC, ZG + 40),
             angle="0")
    _pad(m, LOBBY_PAD[0], LOBBY_PAD[1], "slide_lap")

    return {"slidelap": {"start": pt(START_X, -SL_RC, yaw=0), "mark": pt(MARK_X, -SL_RC, yaw=0),
                         "width": SL_W // 2 - 16, "back": TRACK_BACK, "gates": gates()}}


def _pad(m, x, y, target):
    """A teleporter pad like the park's (park._pad), in the lap's colour."""
    h = 48
    m.box(x - h, y - h, ZGRASS, x + h, y + h, ZG + 4, "oly/pad_slide", detail=True)
    trig = []
    m.box(x - h, y - h, ZG + 4, x + h, y + h, ZG + 68, T["trigger"], entity=trig)
    m.entity("trigger_teleport", trig, target=target)


def gates():
    """The checkpoints in lap order: two on the south straight, one each
    22.5 degrees round the east bend, three on the north straight, one each
    22.5 degrees round the west bend. Each spans the whole track, so nobody
    on it goes wide of one; a gate counts only crossed forwards."""
    half = SL_W // 2
    g = [gate(x, -SL_RC, 0, half, height=GATE_H) for x in (0, 1152)]

    def bend(cx, a0):
        out = []
        for k in range(1, 9):
            a = math.radians(a0 + 22.5 * k)
            z = ZG + int(bank_at(k * CURVE_SEGS / 8)) // 2  # the centre line's height on the bank
            out.append(gate(int(round(cx + SL_RC * math.cos(a))), int(round(SL_RC * math.sin(a))),
                            (a0 + 22.5 * k + 90) % 360, half, z=z, height=GATE_H))
        return out

    g += bend(L, -90)
    g += [gate(x, SL_RC, 180, half, height=GATE_H) for x in (1152, 0, -1152)]
    g += bend(-L, 90)
    return g


def length():
    """The lap from the start line to the finish, along the centre line (units)."""
    return 4 * L + 2 * math.pi * SL_RC - (START_X - MARK_X)


def plan_ring(poly):
    """The track under the stadium on the plan: poly(points, fill)."""
    poly(ring(SL_OUT + SL_WALL), "#2a4f9f")
    poly(ring(SL_OUT), "#55585f")
    poly(ring(SL_IN), "#9cc27a")


def plan(rect, text):
    rect((MAT_X0, -SL_OUT, START_X, -SL_IN), "#bdb8ae")
    rect((BAY[0], -SL_OUT - BAY_D, BAY[1], -SL_OUT), "#bdb8ae")
    for x in CHEVRON_ROWS_S:
        rect((x, -SL_OUT, x + CHEVRON, -SL_IN), "#f0c020")
    for x in CHEVRON_ROWS_N:
        rect((x, SL_IN, x + CHEVRON, SL_OUT), "#f0c020")
    text(0, -SL_RC, "Vuelta deslizante (O-44)")
