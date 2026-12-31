"""O-55: the skate halfpipe, in the park's second row (plot k=0, west).

A long U of slide floor (the slide lap's slick that accelerates when you
strafe, O-44b: the round sets pmove_SlickAccel), running north and gently
downhill. You start on a concrete deck at its top (south) end, slide down it
from wall to wall, and the highest point you reach above the pipe's floor
counts (the game measures it, g_oly_ev_course.c OLY_Halfpipe).

    cross-section (looking north)            along the axis (looking west)

    |clip|                      |clip|        deck  start          finish  run-out
    |    |__ coping    coping __|    |        ____  |                 |
    |    |                      |    |       |    |`-.__  6400 u, 384 down
    | vert                    vert   |       |    |     `-.__          |____|
     \\ 9 strips, 9 deg apart  //                              `-.__  |    |
       `-.___ flat 768 ___.-'

  - the profile: a flat bottom 2 x FLAT wide, then on each side 9 flat strips
    STRIP long, the k-th at k x 9 degrees, then the vertical wall: every
    crease, the wall's too, is 9 degrees. Finer strips would look rounder,
    but Q3's slide move (bg_slidemove.c) takes two planes whose normals are
    closer than 8.1 degrees (dot above 0.99) for the same plane: a player
    leaning on one and running into the next sticks in the crease, as
    slidesim.c showed with 16 strips. Up to 45 degrees (strip 5) the
    walls are walkable ground, so the slide floor accelerates there too.
  - built of columns: each strip is a brush from its riding face down to the
    ground, so the pipe is solid (no hollow under it) and neighbours share
    their vertical sides. Every brush is detail.
  - playerclip over both walls up to the sky (the safety catch): flying out
    over the coping is impossible, and a player above it is still over the
    pipe, so the height counts.
  - the deck (concrete, grip) at the top end is the start box; the run-out
    (concrete) after the finish line stops you, and a pad in it takes you
    back up to the deck. The lobby's pad lands on the deck too (park.py,
    ARRIVAL_Z).
"""
import math

from .kit import *
from . import park

FAMILY = "halfpipe"
X0, Y0, X1, Y1 = park.PLOTS[FAMILY]
CX = (X0 + X1) // 2

FLAT = 384                  # half the flat bottom
STRIP = 128                 # each strip's width (along the profile)
STRIPS = 9                  # strips on each side, 90 / (STRIPS + 1) degrees apart
COPING = 1280               # the coping's height over the floor
COPING_RAIL = 16            # its rail, on the wall's top
DECK_W = 160                # the walls' tops, outside the coping

Y_BACK = Y0 + 128           # the deck's back wall (its inner face)
START_Y = Y_BACK + 640      # the start line: the deck behind it, the slide floor in front
LENGTH = 6400               # start line to finish line
SEG = 800                   # the pipe is built in sections this long
DROP = 384                  # how far the floor goes down over LENGTH (0.06, 3.4 degrees)
FINISH_Y = START_Y + LENGTH
RUNOUT = 640                # concrete after the finish line
END_Y = FINISH_Y + RUNOUT   # the end wall (its inner face)
WALL = 64                   # the end walls' thickness

Z_FINISH = ZG + 64          # the floor at the finish line (and the run-out)
Z_START = Z_FINISH + DROP   # the floor at the start line (and the deck)
assert park.ARRIVAL_Z[FAMILY] == Z_START
assert LENGTH % SEG == 0 and (DROP * SEG) % LENGTH == 0
assert END_Y + WALL <= Y1


def profile():
    """The right half of the cross-section's riding line, from the flat
    bottom's edge to the wall's foot: integer (x, z) over the floor."""
    pts = [(FLAT, 0)]
    x, z = float(FLAT), 0.0
    for k in range(1, STRIPS + 1):
        a = math.radians(90.0 * k / (STRIPS + 1))
        x, z = x + STRIP * math.cos(a), z + STRIP * math.sin(a)
        pts.append((int(round(x)), int(round(z))))
    return pts


PROFILE = profile()
HALF = PROFILE[-1][0]       # the walls' inner faces: CX +- HALF
assert CX - HALF - DECK_W > X0 + 64 and CX + HALF + DECK_W < X1 - 64


def _check_creases():
    """Every crease at least 8.5 degrees (see the module's notes)."""
    dirs = [(1, 0)] + [(b[0] - a[0], b[1] - a[1]) for a, b in zip(PROFILE, PROFILE[1:])] + [(0, 1)]
    angs = [math.degrees(math.atan2(dz, dx)) for dx, dz in dirs]
    for a, b in zip(angs, angs[1:]):
        assert b - a >= 8.5, angs


_check_creases()


def floor_z(y):
    """The pipe floor's height at y (flat on the deck and the run-out)."""
    if y <= START_Y:
        return Z_START
    if y >= FINISH_Y:
        return Z_FINISH
    return Z_START - DROP * (y - START_Y) // LENGTH


def _column(m, xa, za, xb, zb, y0, y1, h0, h1, top, side, zbottom=ZGRASS):
    """A brush from the riding line (xa, za)-(xb, zb) (over the floor, x
    from CX) down to zbottom, from y0 (floor h0) to y1 (floor h1); top is
    its riding face's texture, side the others'. xa < xb."""
    v = [(CX + xa, y0, zbottom), (CX + xb, y0, zbottom), (CX + xb, y1, zbottom), (CX + xa, y1, zbottom),
         (CX + xa, y0, h0 + za), (CX + xb, y0, h0 + zb), (CX + xb, y1, h1 + zb), (CX + xa, y1, h1 + za)]
    faces = [(0, 1, 2), (4, 5, 6), (0, 1, 5), (1, 2, 6), (2, 3, 7), (3, 0, 4)]
    m.world.append(m._brush(v, faces, [side, top, side, side, side, side], True))


def _clip(m, xa, xb, y0, y1, z0, z1):
    """Playerclip over the wall tops, from their sloped top up to the sky."""
    v = [(CX + xa, y0, z0), (CX + xb, y0, z0), (CX + xb, y1, z1), (CX + xa, y1, z1),
         (CX + xa, y0, ZSKY), (CX + xb, y0, ZSKY), (CX + xb, y1, ZSKY), (CX + xa, y1, ZSKY)]
    faces = [(0, 1, 2), (4, 5, 6), (0, 1, 5), (1, 2, 6), (2, 3, 7), (3, 0, 4)]
    m.world.append(m._brush(v, faces, [T["clip"]] * 6, True))


def _section(m, y0, y1, ride, wall_face, floor_tex=None):
    """The U between y0 and y1: floor, strips, walls, coping and the clip
    over them. ride: the strips' and floor's texture; wall_face: the
    vertical walls'. floor_tex(xa, xb): the floor's texture between xa and xb
    (None: ride)."""
    h0, h1 = floor_z(y0), floor_z(y1)
    side = T["apron"]
    # the floor: a yellow centre line on the slide floor
    for xa, xb in ((-FLAT, -16), (-16, 16), (16, FLAT)):
        tex = floor_tex(xa, xb) if floor_tex else ride
        _column(m, xa, 0, xb, 0, y0, y1, h0, h1, tex, side)
    for sgn in (1, -1):
        for (xa, za), (xb, zb) in zip(PROFILE, PROFILE[1:]):
            if sgn < 0:
                (xa, za), (xb, zb) = (-xb, zb), (-xa, za)
            _column(m, xa, za, xb, zb, y0, y1, h0, h1, ride, side)
        # the vertical wall and its coping rail; the wall's top (the deck
        # outside the coping) is concrete
        xa, xb = (HALF, HALF + DECK_W) if sgn > 0 else (-HALF - DECK_W, -HALF)
        v = [(CX + xa, y0, ZGRASS), (CX + xb, y0, ZGRASS), (CX + xb, y1, ZGRASS), (CX + xa, y1, ZGRASS),
             (CX + xa, y0, h0 + COPING - COPING_RAIL), (CX + xb, y0, h0 + COPING - COPING_RAIL),
             (CX + xb, y1, h1 + COPING - COPING_RAIL), (CX + xa, y1, h1 + COPING - COPING_RAIL)]
        inner = 5 if sgn > 0 else 3  # the face toward the pipe (xa side on the right, xb on the left)
        tex = [side] * 6
        tex[inner] = wall_face
        faces = [(0, 1, 2), (4, 5, 6), (0, 1, 5), (1, 2, 6), (2, 3, 7), (3, 0, 4)]
        m.world.append(m._brush(v, faces, tex, True))
        rail =[(CX + xa, y0, h0 + COPING - COPING_RAIL), (CX + xb, y0, h0 + COPING - COPING_RAIL),
                (CX + xb, y1, h1 + COPING - COPING_RAIL), (CX + xa, y1, h1 + COPING - COPING_RAIL),
                (CX + xa, y0, h0 + COPING), (CX + xb, y0, h0 + COPING),
                (CX + xb, y1, h1 + COPING), (CX + xa, y1, h1 + COPING)]
        m.world.append(m._brush(rail, faces, [T["rail"]] * 6, True))
        _clip(m, xa, xb, y0, y1, h0 + COPING, h1 + COPING)


def _end_wall(m, y0, y1, z):
    """A wall across the whole U (y0 to y1), up to the coping, clip above."""
    x0, x1 = CX - HALF - DECK_W, CX + HALF + DECK_W
    m.box(x0, y0, ZGRASS, x1, y1, z + COPING, T["apron"], top=T["rail"], detail=True)
    m.box(x0, y0, z + COPING, x1, y1, ZSKY, T["clip"], detail=True)


def build(m):
    # the deck: the top end, concrete (grip): the start box, with the start line
    deck = T["plaza"]
    _section(m, Y_BACK, START_Y - 32, deck, deck)
    _section(m, START_Y - 32, START_Y, deck, deck, floor_tex=lambda xa, xb: T["line"])
    # the pipe: slide floor, in sections
    for y in range(START_Y, FINISH_Y, SEG):
        _section(m, y, y + SEG, T["slide"], T["slide"],
                 floor_tex=lambda xa, xb: T["slide_lane"] if xa == -16 else T["slide"])
    # the run-out: concrete, the finish line first
    _section(m, FINISH_Y, FINISH_Y + 32, deck, deck, floor_tex=lambda xa, xb: T["line"])
    _section(m, FINISH_Y + 32, END_Y, deck, deck)
    _end_wall(m, Y_BACK - WALL, Y_BACK, Z_START)
    _end_wall(m, END_Y, END_Y + WALL, Z_FINISH)
    # a pad in the run-out back up to the deck (park.py's arrival there)
    h = park.PAD // 2
    px, py = CX, END_Y - 192
    m.box(px - h, py - h, Z_FINISH - 8, px + h, py + h, Z_FINISH + 4, park.PAD_TEX[FAMILY], detail=True)
    trig = []
    m.box(px - h, py - h, Z_FINISH + 4, px + h, py + h, Z_FINISH + 68, T["trigger"], entity=trig)
    m.entity("trigger_teleport", trig, target="park_" + FAMILY)
    return {FAMILY: {"start": pt(CX, START_Y, Z_START, yaw=90), "mark": pt(CX, FINISH_Y, Z_FINISH, yaw=90),
                     "width": HALF, "back": START_Y - Y_BACK - 64}}
