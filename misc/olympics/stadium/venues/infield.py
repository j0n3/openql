"""The infield: the lobby (spawns, sunshades, the ramp down to the
basement), the long jump and jump pad long jump runways with their pits,
the strafe jump lane and the rocket high jump zone with its height scale."""
from .kit import *

# infield, west to east. Lanes run along +x.
LOBBY = (-3840, -1280, -3200, 1280)
STAIRWELL = (-3456, -768, -3200, 768)    # ramp down to the basement (kept from the first layout)
LANE_X0 = -3136
LJ_RUNUP = 1280      # long jump, back wall to the take-off line: 40 m, the athletics runway (4-5 hops)
PJ_RUNUP = 640       # jump pad long jump: 20 m; the pad sets the speed, the run only has to reach it
PJ_Y = (1408, 1664)                      # jump pad long jump: runway, pad, pit
PJ_LINE = LANE_X0 + 1280
PJ_BACK = PJ_LINE - PJ_RUNUP
PJ_RUNWAY = (PJ_BACK, PJ_Y[0], PJ_LINE - 16, PJ_Y[1])
PJ_PAD = (PJ_LINE - 144, PJ_Y[0] + 48, PJ_LINE - 16, PJ_Y[1] - 48)   # flush with the runway
PJ_BOARD = (PJ_LINE - 16, PJ_Y[0], PJ_LINE, PJ_Y[1])
PJ_PIT = (PJ_LINE, PJ_Y[0], 3456, PJ_Y[1])
PJ_APEX = (900, 448)                     # the pad aims at this point (ahead of the pad, height)
LJ_Y = (896, 1152)                       # long jump
LJ_LINE = -576
LJ_BACK = LJ_LINE - LJ_RUNUP
LJ_RUNWAY = (LJ_BACK, LJ_Y[0], LJ_LINE - 16, LJ_Y[1])
LJ_BOARD = (LJ_LINE - 16, LJ_Y[0], LJ_LINE, LJ_Y[1])
LJ_PIT = (LJ_LINE, LJ_Y[0], LJ_LINE + 1664, LJ_Y[1])
PIT_MARK_STEP = 32                       # a distance line across the pits every metre from the take-off line
PIT_MARK_THIN, PIT_MARK_WIDE = 2, 6      # line widths; the wide one every 5 m
SJ_Y = (-256, 256)                       # strafe jump lane
SJ_START = -3008
SJ_GATE = SJ_START + 3904                # strafe jump: 124 m from the back wall to the gate
SJ_BACK = SJ_START - START_BACK
SJ_LANE = (SJ_BACK, SJ_Y[0], 4096, SJ_Y[1])
RJ_ZONE = (1280, -1664, 3328, -768)      # rocket high jump, scale on its east side
RJ_SCALE = (3360, -1536, 3392, -896)


def pit_marks(line, pit):
    """White distance lines across a pit, flush with the sand like the boards:
    one every metre from the take-off line, a wider one every 5 m."""
    marks = []
    k = 1
    while True:
        half = (PIT_MARK_WIDE if k % 5 == 0 else PIT_MARK_THIN) // 2
        x = line + PIT_MARK_STEP * k
        if x + half > pit[2] - PIT_MARK_STEP // 2:
            return marks
        marks.append((x - half, pit[1], x + half, pit[3]))
        k += 1


PIT_MARKS = pit_marks(LJ_LINE, LJ_PIT) + pit_marks(PJ_LINE, PJ_PIT)

INFIELD_PAVED = [(r, T["line"]) for r in PIT_MARKS] + [
    (LOBBY, T["lobby"]),
    (PJ_PAD, T["jumppad"]), (PJ_BOARD, T["line"]), (PJ_RUNWAY, T["track"]), (PJ_PIT, T["sand"]),
    (LJ_BOARD, T["line"]), (LJ_RUNWAY, T["track"]), (LJ_PIT, T["sand"]),
    ((SJ_START - 16, SJ_Y[0], SJ_START, SJ_Y[1]), T["line"]),
    ((SJ_GATE, SJ_Y[0], SJ_GATE + 16, SJ_Y[1]), T["line"]), (SJ_LANE, T["track"]),
    (RJ_ZONE, T["apron"]),
]

PENS = [(LJ_BACK, LJ_Y), (PJ_BACK, PJ_Y), (SJ_BACK, SJ_Y)]


def build_paving(m):
    """Runways, pits and pads are 8 units proud of the grass."""
    def paved(x, y):
        for r, t in INFIELD_PAVED:
            if inside(x, y, r):
                return t
        return None

    for r, _ in INFIELD_PAVED:
        fill_region(m, r, [STAIRWELL] if r is LOBBY else [], [q for q, _ in INFIELD_PAVED if q is not r], paved)


def fill_region(m, r, holes, cuts, paved):
    """Paves rectangle r from ZGRASS to ZG where r is the first paved region
    that covers a cell (regions listed earlier win)."""
    xs = {r[0], r[2]}
    ys = {r[1], r[3]}
    for q in list(holes) + list(cuts):
        for x in (q[0], q[2]):
            if r[0] < x < r[2]:
                xs.add(x)
        for y in (q[1], q[3]):
            if r[1] < y < r[3]:
                ys.add(y)
    xs, ys = sorted(xs), sorted(ys)
    for j in range(len(ys) - 1):
        for i in range(len(xs) - 1):
            cx, cy = (xs[i] + xs[i + 1]) / 2, (ys[j] + ys[j + 1]) / 2
            if any(inside(cx, cy, h) for h in holes):
                continue
            first = next(q for q, _ in INFIELD_PAVED if inside(cx, cy, q))
            if first is not r:
                continue
            t = paved(cx, cy)
            # O-60: a jump pad shows its one ring over the cell, not world aligned quarter rings
            top = fitted(t, xs[i], ys[j], xs[i + 1], ys[j + 1], JUMPPAD_PX) if t == T["jumppad"] else None
            m.box(xs[i], ys[j], ZGRASS, xs[i + 1], ys[j + 1], ZG, t, top=top, detail=True)


def build_jumppad(m):
    """Jump pad long jump: the pad is part of the runway, the trigger sits on it."""
    trig = []
    m.box(PJ_PAD[0], PJ_PAD[1], ZG, PJ_PAD[2], PJ_PAD[3], ZG + 16, T["trigger"], entity=trig)
    m.entity("trigger_push", trig, target="pj_apex")
    m.entity("target_position", targetname="pj_apex",
             origin="%d %d %d" % (PJ_PAD[2] + PJ_APEX[0], sum(PJ_Y) // 2, ZG + EYE + PJ_APEX[1]))


def build_rj_scale(m):
    """Rocket high jump: a free standing height scale, a band every 2 m (64 u) up to 48 m."""
    sx0, sy0, sx1, sy1 = RJ_SCALE
    for k in range(24):
        m.box(sx0, sy0, ZG + 64 * k, sx1, sy1, ZG + 64 * (k + 1), T["band_a"] if k % 2 == 0 else T["band_b"], detail=True)
    m.box(sx1, sy0 - 32, ZG, sx1 + 48, sy0, ZG + 1600, T["tower"], detail=True)
    m.box(sx1, sy1, ZG, sx1 + 48, sy1 + 32, ZG + 1600, T["tower"], detail=True)
    m.box(sx1, sy0, ZG, sx1 + 32, sy1, ZG + 1536, T["facade"], detail=True)


def build_sunshades(m):
    """Sunshades over the lobby."""
    for ux, uy in ((-3776, -768), (-3776, 768), (-3520, -1088), (-3520, 1088)):
        m.box(ux - 6, uy - 6, ZG, ux + 6, uy + 6, ZG + 136, T["tower"], detail=True)
        m.pyramid(octagon(ux, uy, 128), ZG + 128, (ux, uy, ZG + 176), T["canopy"])


def build_spawns(m):
    """Spawns in the lobby, facing the field."""
    for sx, sys_ in [(-3648, y) for y in (-1024, -640, -256, 256, 640, 1024)] + \
                    [(-3328, y) for y in (-1152, -960, 960, 1152)]:
        m.entity("info_player_deathmatch", origin="%d %d %d" % (sx, sys_, ZG + 32), angle="0")


def stations():
    return {
        "longjump": {"start": pt(LJ_BACK + START_BACK, sum(LJ_Y) // 2), "mark": pt(LJ_LINE, sum(LJ_Y) // 2),
                     "width": (LJ_Y[1] - LJ_Y[0]) // 2, "back": START_BACK},
        "padjump": {"start": pt(PJ_BACK + START_BACK, sum(PJ_Y) // 2), "mark": pt(PJ_LINE, sum(PJ_Y) // 2),
                    "width": (PJ_Y[1] - PJ_Y[0]) // 2, "back": START_BACK},
        "strafejump": {"start": pt(SJ_START, sum(SJ_Y) // 2), "mark": pt(SJ_GATE, sum(SJ_Y) // 2), "width": 192,
                       "back": START_BACK},
    }
