"""The park circuit (O-29's courses): the bunny hop curve, the slalom and the
obstacle course side by side in the course plot, west to east, all run
north from a start box at their south end; and the 200 m run, which uses
the stadium's track (east bend, then the north straight), so its start box
and lines are built here too. Gates go in the station file; the numbers are
in docs/olympics/BACKLOG.md (O-29).

    x 1760         3264 3328   3840 4096       4608
    | bhop S lanes    |  | slalom |  | obstacles |      north: bends, finishes
    | 1 |m| 2 |m| 3   |  | poles  |  | pit, deck |
    start              start        start              south: the walk
"""
import math

from .kit import *
from .park import PLOTS
from . import bowl

PLOT = PLOTS["course"]
PLOT_X0, PLOT_Y0, PLOT_X1, PLOT_Y1 = PLOT
WALL_H = 128            # lane walls: higher than any jump (CPM's double jump reaches about 100)

# ---------------------------------------------------------------- bunny hop curve
# An S of three lanes (12 m wide) between two medians: up the first lane,
# round the north bend, down the middle lane, round the south bend, up the
# last lane to the finish. 207 m along the lanes' middle. (A U would finish
# facing back the way it started: the game wants the start behind the
# finish, as on every course.)
BH_X0 = 1760
BH_LANE, BH_MEDIAN = 384, 176
BH_L = [BH_X0 + k * (BH_LANE + BH_MEDIAN) for k in range(3)]   # each lane's west edge
BH_START, BH_TOP, BH_BOTTOM, BH_FINISH = 7168, 9600, 8192, 9216
BH_RIN, BH_ROUT = BH_MEDIAN // 2, BH_MEDIAN // 2 + BH_LANE      # 88, 472: the bends round each median's end
BH_SEGS = 12


def bh_cx(k):
    return BH_L[k] + BH_LANE // 2


# ---------------------------------------------------------------- slalom
SL_X0, SL_X1 = 3328, 3840                 # the lane, 16 m wide
SL_CX = (SL_X0 + SL_X1) // 2
SL_START, SL_FINISH = 7296, 11776         # 140 m
SL_POLES = [7808 + 384 * k for k in range(10)]   # 10 poles, 12 m apart, the first 16 m from the start
SL_POLE = 8                               # half side of a pole
SL_GATE_W = 120                           # half width of a gate: from the pole's side to near the lane's edge
SL_POLE_H = 192


def sl_side(k):
    """-1: pole k is passed on its west side (the runner's left), +1: east."""
    return -1 if k % 2 == 0 else 1


# ---------------------------------------------------------------- obstacle course
OB_CX = 4352
OB_HALF = 96                              # the deck is 6 m wide
OB_Z = 120                                # deck height over the pit
OB_STEP = 40                              # each step: more than a step up (18), less than a jump (about 60)
OB_START, OB_FINISH = 7296, 11008         # 116 m
OB_STEPS = [(7552 + 128 * k, 7680 + 128 * k, OB_STEP * (k + 1)) for k in range(3)]
OB_DECKS = [(7936, 8192), (8288, 8480), (8608, 8800), (8960, 9216),   # gaps of 3, 4 and 5 m
            (9984, 11264)]                                            # after the beam: tunnel and finish
OB_BEAM = (9216, 9984, 8)                 # 24 m long, 16 wide (half 8)
OB_TUNNEL = (10240, 10752, 48, 48)        # 16 m long, 3 m wide inside (half 48), 48 high (a crouch is 40)
OB_RAMP = (11264, 11648)                  # back down to the grass after the finish
OB_PIT = (4096, 7488, 4608, 11264)        # sand under the deck
OB_CHECKPOINTS = [7968, 9024, 10048, 10720]   # gates: top of the steps, after the gaps, after the beam, the tunnel


def gate(x, y, yaw, width, z=ZG, height=None):
    g = {"x": x, "y": y, "z": z + EYE, "yaw": yaw, "width": width}
    if height:
        g["height"] = height
    return g


def frame(x, y, yaw):
    """A local frame at (x, y): a point at a along the yaw and b to its left."""
    dx, dy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return lambda a, b: (x + a * dx - b * dy, y + a * dy + b * dx)


def quad(f, a0, a1, b0, b1):
    return [f(a0, b0), f(a1, b0), f(a1, b1), f(a0, b1)]


def rpen(m, x, y, yaw, half, back):
    """O-24's start pen (kit.pen) for a start line through (x, y) facing yaw,
    half wide: the back wall `back` behind the line, a short wall down each
    side, playerclip above."""
    f = frame(x, y, yaw)
    for a0, a1, b0, b1 in ((-back - PEN_WALL, -back, -half - PEN_WALL, half + PEN_WALL),
                           (-back, -back + PEN_SIDE, -half - PEN_WALL, -half),
                           (-back, -back + PEN_SIDE, half, half + PEN_WALL)):
        q = quad(f, a0, a1, b0, b1)
        m.prism(q, ZGRASS, ZG + PEN_HEIGHT, T["barrier"])
        m.prism(q, ZG + PEN_HEIGHT, ZG + PEN_CLIP, T["clip"])


def pave(m, bounds, marks, tex, z0=ZGRASS, z1=ZG):
    """A floor slab over bounds, top z1, with marks [(rect, tex)] flush in it
    (lines, mats): the slab is cut on their edges; cells in a row with the
    same texture are one brush. Detail, like the infield's paving."""
    xs, ys = {bounds[0], bounds[2]}, {bounds[1], bounds[3]}
    for r, _ in marks:
        xs.update(x for x in (r[0], r[2]) if bounds[0] < x < bounds[2])
        ys.update(y for y in (r[1], r[3]) if bounds[1] < y < bounds[3])
    xs, ys = sorted(xs), sorted(ys)

    def tex_at(x, y):
        return next((t for r, t in marks if inside(x, y, r)), tex)

    for j in range(len(ys) - 1):
        run = None
        for i in range(len(xs) - 1):
            t = tex_at((xs[i] + xs[i + 1]) / 2, (ys[j] + ys[j + 1]) / 2)
            if run and run[1] == t:
                run[2] = xs[i + 1]
                continue
            if run:
                m.box(run[0], ys[j], z0, run[2], ys[j + 1], z1, run[1], detail=True)
            run = [xs[i], t, xs[i + 1]]
        m.box(run[0], ys[j], z0, run[2], ys[j + 1], z1, run[1], detail=True)


def wall(m, x0, y0, x1, y1, h=WALL_H):
    m.box(x0, y0, ZGRASS, x1, y1, ZG + h, T["barrier"], top=T["facade"], detail=True)


# ---------------------------------------------------------------- the 200 m on the track
# Anticlockwise, as athletics runs: from the east bend round to the north
# straight, finish at x -1600 (opposite the 100 m start). Measured, as on a
# real track, 30 cm (10 u) out from the inside edge of lane 1. Lanes 1 to 4
# (the 100 m's lanes on the other straight): gates every 12 degrees round the
# bend keep runners in them.
RUN_RM = bowl.R_INFIELD + 10
RUN_RMID = bowl.R_INFIELD + 2 * bowl.LANE_W          # the middle of lanes 1 to 4
RUN_HALF = 2 * bowl.LANE_W                           # half of lanes 1 to 4
RUN_FINISH_X = -1600
RUN_LEN = 6400                                       # 200 m
RUN_STRAIGHT = bowl.HALF_STRAIGHT - RUN_FINISH_X     # 3904 on the north straight
RUN_A0 = 90 - math.degrees((RUN_LEN - RUN_STRAIGHT) / RUN_RM)   # the start's angle on the east bend (20.6)
RUN_GATE_A = [a for a in range(30, 91, 12)]          # 30 .. 90 degrees


def bend_at(a, r):
    """A point of the east bend: angle a (degrees, 0 east, 90 north) at radius r."""
    return (bowl.HALF_STRAIGHT + r * math.cos(math.radians(a)), r * math.sin(math.radians(a)))


def build_run(m):
    sx, sy = bend_at(RUN_A0, RUN_RMID)
    yaw = RUN_A0 + 90
    rpen(m, sx, sy, yaw, RUN_HALF, TRACK_BACK)
    # the lines: 1 u proud of the track (the track is the bowl's, not ours)
    f = frame(sx, sy, yaw)
    m.prism(quad(f, -16, 0, -RUN_HALF, RUN_HALF), ZG, ZG + 1, T["line"])
    m.box(RUN_FINISH_X - 16, bowl.R_INFIELD, ZG, RUN_FINISH_X, bowl.R_INFIELD + 2 * RUN_HALF, ZG + 1, T["line"],
          detail=True)
    gates = [gate(round(bend_at(a, RUN_RMID)[0]), round(bend_at(a, RUN_RMID)[1]), a + 90, RUN_HALF)
             for a in RUN_GATE_A]
    return {"start": pt(round(sx), round(sy), yaw=round(yaw, 1)),
            "mark": pt(RUN_FINISH_X, RUN_RMID, yaw=180), "width": RUN_HALF - 16, "back": TRACK_BACK,
            "gates": gates}


# ---------------------------------------------------------------- the park courses
def build_bhop(m):
    # the medians: median 1 from the start line to the north bend, median 2
    # from the south bend to the north bend's outer wall
    med = [(BH_L[0] + BH_LANE, BH_START, BH_L[1], BH_TOP), (BH_L[1] + BH_LANE, BH_BOTTOM, BH_L[2], BH_TOP)]
    bends = [((med[0][0] + med[0][2]) // 2, BH_TOP, 0, 180), ((med[1][0] + med[1][2]) // 2, BH_BOTTOM, 180, 360)]
    # floors: the three lanes (start and finish lines in them) and the bends
    pave(m, (BH_L[0], BH_START - TRACK_BACK - PEN_WALL, BH_L[0] + BH_LANE, BH_TOP),
         [((BH_L[0], BH_START - 16, BH_L[0] + BH_LANE, BH_START), T["line"])], T["track"])
    pave(m, (BH_L[1], BH_BOTTOM, BH_L[1] + BH_LANE, BH_TOP), [], T["track"])
    pave(m, (BH_L[2], BH_BOTTOM, BH_L[2] + BH_LANE, BH_TOP),
         [((BH_L[2], BH_FINISH, BH_L[2] + BH_LANE, BH_FINISH + 16), T["line"])], T["track"])
    for cx, cy, a0, a1 in bends:
        def ring(a, r):
            return (cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a)))

        for k in range(BH_SEGS):
            s0, s1 = a0 + (a1 - a0) * k / BH_SEGS, a0 + (a1 - a0) * (k + 1) / BH_SEGS
            m.prism([ring(s0, BH_RIN), ring(s1, BH_RIN), ring(s1, BH_ROUT), ring(s0, BH_ROUT)], ZGRASS, ZG, T["track"])
            m.prism([ring(s0, BH_ROUT), ring(s1, BH_ROUT), ring(s1, BH_ROUT + 16), ring(s0, BH_ROUT + 16)],
                    ZGRASS, ZG + WALL_H, T["barrier"], top=T["facade"])
        # the median's end is round: the inside of the bend
        m.prism([ring(a0 + (a1 - a0) * k / BH_SEGS, BH_RIN) for k in range(BH_SEGS + 1)],
                ZGRASS, ZG + WALL_H, T["barrier"], top=T["facade"])
    for r in med:
        wall(m, *r)
    # the outer walls: from the start line on, so the start box is open at its sides
    wall(m, BH_L[0] - 16, BH_START, BH_L[0], BH_TOP)
    wall(m, BH_L[2] + BH_LANE, BH_BOTTOM, BH_L[2] + BH_LANE + 16, BH_TOP)
    rpen(m, bh_cx(0), BH_START, 90, BH_LANE // 2, TRACK_BACK)
    # gates every 45 degrees round each bend: the north one clockwise, the south one anticlockwise
    rmid, half = (BH_RIN + BH_ROUT) // 2, (BH_ROUT - BH_RIN) // 2
    gates = []
    for (cx, cy, _, _), angles, turn in ((bends[0], (180, 135, 90, 45, 0), -90), (bends[1], (180, 225, 270, 315, 360), 90)):
        gates += [gate(round(cx + rmid * math.cos(math.radians(a))), round(cy + rmid * math.sin(math.radians(a))),
                       (a + turn) % 360, half) for a in angles]
    return {"start": pt(bh_cx(0), BH_START, yaw=90), "mark": pt(bh_cx(2), BH_FINISH, yaw=90),
            "width": BH_LANE // 2 - 16, "back": TRACK_BACK, "gates": gates}


def build_slalom(m):
    marks = [((SL_X0, SL_START - 16, SL_X1, SL_START), T["line"]),
             ((SL_X0, SL_FINISH, SL_X1, SL_FINISH + 16), T["line"]),
             ((SL_X0, SL_START, SL_X0 + 8, SL_FINISH), T["line"]), ((SL_X1 - 8, SL_START, SL_X1, SL_FINISH), T["line"])]
    gates = []
    for k, y in enumerate(SL_POLES):
        s = sl_side(k)
        # the gate's white line on the floor, from the pole to the lane's edge
        x0, x1 = (SL_X0 + 8, SL_CX - SL_POLE) if s < 0 else (SL_CX + SL_POLE, SL_X1 - 8)
        marks.append(((x0, y - 4, x1, y + 4), T["line"]))
        gates.append(gate(SL_CX + s * (SL_POLE + SL_GATE_W), y, 90, SL_GATE_W))
        m.box(SL_CX - SL_POLE, y - SL_POLE, ZG, SL_CX + SL_POLE, y + SL_POLE, ZG + SL_POLE_H, T["hurdle"], detail=True)
    pave(m, (SL_X0, SL_START - TRACK_BACK - PEN_WALL, SL_X1, SL_FINISH + 256), marks, T["track"])
    rpen(m, SL_CX, SL_START, 90, (SL_X1 - SL_X0) // 2, TRACK_BACK)
    return {"start": pt(SL_CX, SL_START, yaw=90), "mark": pt(SL_CX, SL_FINISH, yaw=90),
            "width": (SL_X1 - SL_X0) // 2 - 16, "back": TRACK_BACK, "gates": gates}


def build_obstacles(m):
    x0, x1 = OB_CX - OB_HALF, OB_CX + OB_HALF
    lane0, lane1 = OB_CX - 128, OB_CX + 128
    # the run-in to the steps, with its start line, and the sand pit under the deck
    pave(m, (lane0, OB_START - TRACK_BACK - PEN_WALL, lane1, OB_PIT[1]),
         [((lane0, OB_START - 16, lane1, OB_START), T["line"])], T["track"])
    pave(m, OB_PIT, [], T["sand"])
    rpen(m, OB_CX, OB_START, 90, 128, TRACK_BACK)
    for y0, y1, z in OB_STEPS:
        m.box(x0, y0, ZG, x1, y1, ZG + z, T["facade"], top=T["track"], detail=True)
    for y0, y1 in OB_DECKS:
        if y0 < OB_FINISH < y1:
            # the finish line, flush in the deck's top
            m.box(x0, y0, ZG, x1, OB_FINISH, ZG + OB_Z, T["facade"], top=T["track"], detail=True)
            m.box(x0, OB_FINISH, ZG, x1, OB_FINISH + 16, ZG + OB_Z, T["facade"], top=T["line"], detail=True)
            y0 = OB_FINISH + 16
        m.box(x0, y0, ZG, x1, y1, ZG + OB_Z, T["facade"], top=T["track"], detail=True)
    by0, by1, bh = OB_BEAM
    m.box(OB_CX - bh, by0, ZG, OB_CX + bh, by1, ZG + OB_Z, T["facade"], top=T["hurdle"], detail=True)
    ty0, ty1, th, tz = OB_TUNNEL
    top = ZG + OB_Z + 128
    m.box(x0, ty0, ZG + OB_Z, OB_CX - th, ty1, top, T["barrier"], top=T["facade"], detail=True)
    m.box(OB_CX + th, ty0, ZG + OB_Z, x1, ty1, top, T["barrier"], top=T["facade"], detail=True)
    m.box(OB_CX - th, ty0, ZG + OB_Z + tz, OB_CX + th, ty1, top, T["barrier"], top=T["facade"], detail=True)
    m.box(x0, ty0, top, x1, ty1, top + 128, T["clip"], detail=True)
    m.ramp(x0, x1, OB_RAMP[1], OB_RAMP[0], ZGRASS, ZG + OB_Z, T["track"], detail=True)
    gates = [gate(OB_CX, y, 90, th if ty0 <= y <= ty1 else OB_HALF, z=ZG + OB_Z, height=tz // 2 if ty0 <= y <= ty1 else 48)
             for y in OB_CHECKPOINTS]
    return {"start": pt(OB_CX, OB_START, yaw=90), "mark": pt(OB_CX, OB_FINISH, ZG + OB_Z, yaw=90),
            "width": 112, "back": TRACK_BACK, "gates": gates}


def build(m):
    """The venue's geometry, inside PLOT (and the 200 m's on the track); returns its stations."""
    return {"run": build_run(m), "bhopcurve": build_bhop(m), "slalom": build_slalom(m),
            "obstacles": build_obstacles(m)}


def plan(rect, text):
    rect((BH_L[0], BH_START, BH_L[2] + BH_LANE, BH_TOP), "#c0503a")
    rect((BH_L[0], BH_TOP, BH_L[1] + BH_LANE, BH_TOP + BH_ROUT), "#c0503a")
    rect((BH_L[1], BH_BOTTOM - BH_ROUT, BH_L[2] + BH_LANE, BH_BOTTOM), "#c0503a")
    rect((BH_L[0] + BH_LANE, BH_START, BH_L[1], BH_TOP), "#2a4f9f")
    rect((BH_L[1] + BH_LANE, BH_BOTTOM, BH_L[2], BH_TOP), "#2a4f9f")
    text(bh_cx(1), BH_START - 300, "Curva bhop")
    rect((SL_X0, SL_START, SL_X1, SL_FINISH), "#c0503a")
    for y in SL_POLES:
        rect((SL_CX - 24, y - 24, SL_CX + 24, y + 24), "#f0c020")
    text(SL_CX, SL_START - 300, "Slalom")
    rect(OB_PIT, "#ead9a8")
    rect((OB_CX - OB_HALF, OB_STEPS[0][0], OB_CX + OB_HALF, OB_RAMP[1]), "#bdb8ae")
    text(OB_CX, OB_START - 300, "Obstáculos")
    sx, sy = bend_at(RUN_A0, RUN_RMID)
    rect((sx - 48, sy - 48, sx + 48, sy + 48), "#fff")
    text(sx - 400, sy, "Salida 200 m")
