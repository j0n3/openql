"""O-44: the slick lap, a closed track of slick ice round the outside of the
stadium, on the plaza between the facade and the map's sky walls.

The track follows the bowl's own oval (every ring is the set of points at a
distance r from the segment (-HALF_STRAIGHT, 0)-(HALF_STRAIGHT, 0)), 20 m
wide from SL_IN to SL_OUT. One lap runs anticlockwise, like the stadium's
races: east down the south straight, round the east bend, west along the
north straight, round the west bend and back east to the finish.

    - the floor is textures/oly/slick (surfaceparm slick, shaders.py): no
      friction, so players gain speed by strafing as in the air
    - the bends are banked: the outer edge rises BANK over the track's width,
      eased in and out over the first and last BANK_EASE of each bend, so a
      fast player can ride the bank round instead of the wall
    - a low inner wall, a higher outer wall and playerclip above both: no way
      off the track and no shortcut over the facade side
    - on the south straight, the start: a concrete start box (back 3 m, grip,
      so players can stand still) behind the start line, and in front of it
      a concrete run-off where finishers stop. The finish line is just before
      the run-off, so a lap is the whole loop but those 15 m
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
SL_W = 640                    # 20 m wide
SL_OUT = SL_IN + SL_W
SL_RC = SL_IN + SL_W // 2     # the centre line
SL_WALL = 16
INNER_H = 64                  # the inner wall, above the floor
OUTER_H = 96                  # the outer wall, above the floor's outer edge
CLIP_H = 768                  # playerclip above the walls, this high over the floor
BANK = 256                    # the bends' outer edge, above the inner (about 22 degrees)
CURVE_SEGS = 32               # per bend (5.6 degrees each)
BANK_EASE = 6                 # segments to ease the bank in and out

START_X = -1024               # the start line on the south straight, facing east
RUNOFF = 384                  # 12 m of grip in front of the start box
MAT_X0 = START_X - TRACK_BACK - RUNOFF
MARK_X = MAT_X0 - 16          # the finish line: a player's box reaches the run-off as it crosses
LINE = 16                     # painted lines, flush (slick too)
BAY = (-1408, -1248)          # the bay with the pad back to the lobby, off the outer wall (x)
BAY_D = 224                   # its depth
GATE_H = 512                  # gates count this far above and below their centre (banks, jumps)
LOBBY_PAD = (-3776, 672)      # with park.py's lobby pads, below the ice one

assert bowl.HY0 + 256 < -(SL_OUT + SL_WALL + BAY_D) and L + SL_OUT + SL_WALL + 256 < bowl.HX1


def ring_samples():
    """Stations round the lap, in its order: (centre x, normal x, normal y,
    bank). A point of ring r is (cx + r*nx, r*ny); bank is the outer edge's
    height. The south straight comes first, from the west bend's end; each
    straight is a single segment (the floor's marks are cut by pave())."""
    s = [(-L, 0.0, -1.0, 0), (L, 0.0, -1.0, 0)]
    for side, a0 in ((L, -90), (-L, 90)):
        for k in range(1, CURVE_SEGS + 1):
            a = math.radians(a0 + 180 * k / CURVE_SEGS)
            ease = min(k, CURVE_SEGS - k) / BANK_EASE
            s.append((side, math.cos(a), math.sin(a), int(round(BANK * min(1.0, ease)))))
        if side == L:
            s.append((-L, 0.0, 1.0, 0))   # the north straight's west end (its east end closed the bend)
    return s[:-1]                         # the west bend's last station is the first one


SAMPLES = ring_samples()


def at(smp, r):
    return (smp[0] + r * smp[1], r * smp[2])


def ring(r):
    return [at(s, r) for s in SAMPLES]


def _bend_floor(m, s0, s1):
    """One segment of a bend: the floor from SL_IN (at ZG) up to the bank
    at SL_OUT; two triangles where the bank changes, so each top is flat."""
    a0, a1, b1, b0 = at(s0, SL_IN), at(s1, SL_IN), at(s1, SL_OUT), at(s0, SL_OUT)
    h0, h1 = ZG + s0[3], ZG + s1[3]
    if h0 == h1:
        m.prism([a0, a1, b1, b0], ZGRASS, [ZG, ZG, h1, h0], T["apron"], top=T["slick_ice"])
        return
    m.prism([a0, a1, b1], ZGRASS, [ZG, ZG, h1], T["apron"], top=T["slick_ice"])
    m.prism([a0, b1, b0], ZGRASS, [ZG, h1, h0], T["apron"], top=T["slick_ice"])


def _band(s0, s1, ra, rb):
    return [at(s0, ra), at(s1, ra), at(s1, rb), at(s0, rb)]


def _walls(m, poly_in, poly_out, top):
    """The inner and outer walls of a stretch, with playerclip above them;
    top is the floor's highest point along the outer edge."""
    m.prism(poly_in, ZGRASS, ZG + INNER_H, T["barrier"], top=T["facade"])
    m.prism(poly_in, ZG + INNER_H, ZG + CLIP_H, T["clip"])
    if poly_out:
        m.prism(poly_out, ZGRASS, top + OUTER_H, T["barrier"], top=T["facade"])
        m.prism(poly_out, top + OUTER_H, top + CLIP_H, T["clip"])


def build(m):
    """The track, its walls, the start and finish, the bay and the pads;
    returns the station."""
    # the bends (every segment that is not a straight)
    for k in range(len(SAMPLES)):
        s0, s1 = SAMPLES[k], SAMPLES[(k + 1) % len(SAMPLES)]
        if s0[2] == s1[2] and abs(s0[2]) == 1.0:
            continue  # a straight: below
        _bend_floor(m, s0, s1)
        _walls(m, _band(s0, s1, SL_IN - SL_WALL, SL_IN), _band(s0, s1, SL_OUT, SL_OUT + SL_WALL),
               ZG + max(s0[3], s1[3]))

    # the south straight: the slick floor with the finish line, the run-off
    # and start box (concrete) and the start line
    sy0, sy1 = -SL_OUT, -SL_IN
    marks = [((MARK_X - LINE // 2, sy0, MARK_X + LINE // 2, sy1), T["slick_line"]),
             ((MAT_X0, sy0, START_X, sy1), T["apron"]),
             ((START_X, sy0, START_X + LINE, sy1), T["slick_line"])]
    pave(m, (-L, sy0, L, sy1), marks, T["slick_ice"])
    _walls(m, [(-L, sy1), (L, sy1), (L, sy1 + SL_WALL), (-L, sy1 + SL_WALL)], None, ZG)
    for x0, x1 in ((-L, BAY[0]), (BAY[1], L)):  # the outer wall, open at the bay
        m.box(x0, sy0 - SL_WALL, ZGRASS, x1, sy0, ZG + OUTER_H, T["barrier"], top=T["facade"], detail=True)
        m.box(x0, sy0 - SL_WALL, ZG + OUTER_H, x1, sy0, ZG + CLIP_H, T["clip"], detail=True)
    # the north straight
    ny0, ny1 = SL_IN, SL_OUT
    m.box(-L, ny0, ZGRASS, L, ny1, ZG, T["apron"], top=T["slick_ice"], detail=True)
    m.box(-L, ny0 - SL_WALL, ZGRASS, L, ny0, ZG + INNER_H, T["barrier"], top=T["facade"], detail=True)
    m.box(-L, ny0 - SL_WALL, ZG + INNER_H, L, ny0, ZG + CLIP_H, T["clip"], detail=True)
    m.box(-L, ny1, ZGRASS, L, ny1 + SL_WALL, ZG + OUTER_H, T["barrier"], top=T["facade"], detail=True)
    m.box(-L, ny1, ZG + OUTER_H, L, ny1 + SL_WALL, ZG + CLIP_H, T["clip"], detail=True)

    # the bay off the outer wall, with the pad back to the lobby
    by0 = sy0 - BAY_D
    m.box(BAY[0], by0, ZGRASS, BAY[1], sy0, ZG, T["apron"], detail=True)
    for r in ((BAY[0] - SL_WALL, by0 - SL_WALL, BAY[1] + SL_WALL, by0), (BAY[0] - SL_WALL, by0, BAY[0], sy0 - SL_WALL),
              (BAY[1], by0, BAY[1] + SL_WALL, sy0 - SL_WALL)):
        m.box(r[0], r[1], ZGRASS, r[2], r[3], ZG + OUTER_H, T["barrier"], top=T["facade"], detail=True)
        m.box(r[0], r[1], ZG + OUTER_H, r[2], r[3], ZG + CLIP_H, T["clip"], detail=True)
    bx, byc = (BAY[0] + BAY[1]) // 2, by0 + 96
    _pad(m, bx, byc, "park_lobby")

    # the lobby's pad to the start box
    m.entity("misc_teleporter_dest", targetname="slick_lap", origin="%d %d %d" % (START_X - 48, -SL_RC, ZG + 40),
             angle="0")
    _pad(m, LOBBY_PAD[0], LOBBY_PAD[1], "slick_lap")

    return {"slicklap": {"start": pt(START_X, -SL_RC, yaw=0), "mark": pt(MARK_X, -SL_RC, yaw=0),
                         "width": SL_W // 2 - 16, "back": TRACK_BACK, "gates": gates()}}


def _pad(m, x, y, target):
    """A teleporter pad like the park's (park._pad), in the lap's colour."""
    h = 48
    m.box(x - h, y - h, ZGRASS, x + h, y + h, ZG + 4, "oly/pad_slick", detail=True)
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
            a = a0 + 22.5 * k
            # the centre line's height on the bank at this angle
            seg = k * CURVE_SEGS / 8
            ease = min(seg, CURVE_SEGS - seg) / BANK_EASE
            z = ZG + int(BANK * min(1.0, ease)) // 2
            r = math.radians(a)
            out.append(gate(int(round(cx + SL_RC * math.cos(r))), int(round(SL_RC * math.sin(r))), (a + 90) % 360,
                            half, z=z, height=GATE_H))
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
    poly(ring(SL_OUT), "#bfe3ef")
    poly(ring(SL_IN), "#9cc27a")


def plan(rect, text):
    rect((MAT_X0, -SL_OUT, START_X, -SL_IN), "#bdb8ae")
    rect((BAY[0], -SL_OUT - BAY_D, BAY[1], -SL_OUT), "#bdb8ae")
    text(0, -SL_RC, "Vuelta en hielo (O-44)")
