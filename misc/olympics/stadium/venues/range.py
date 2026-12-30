"""The shooting range (O-32, the aim events). West to east in the plot:

  - long rail (raildist): a 512 wide lane with a white line every 16 m,
    targets from 24 m to 200 m, a white backstop at the far end;
  - run and rail (runrail): a 200 m red lane closed by low walls, a start
    box with a pen behind it (O-24), the finish, and 18 targets over the
    lane at both sides and many heights (two past the finish: hit them
    before you cross), a backstop behind. Six of them (O-42) stand in a
    glass case open at the back: the glass stops rails, so they can only be
    hit once you are past them, turned round;
  - a paved walk north from the arrival;
  - the east column, one shooting spot after another going north: flick rail
    (a bay walled on three sides), lightning tracking (a bay, the target
    moves in front of its back wall), moving target (a paved field with the
    ball rolling on it and a backstop), skeet (two houses that throw the
    discs) and the flying target (open sky).

Each spot is a white square on a paved pad; the station's start is on it
(the start flag is planted there: the spot stations have no second point).
Only one event runs at a time and every player sees only their own targets
(and whoever follows them), so the fields may overlap. The targets are
drawn as discs as big as their hit test and centred on it (O-34,
textures/oly/target): hit size 14 unless said. The numbers are in
docs/olympics/BACKLOG.md (O-32, O-34).
"""
import math

from .kit import *
from .park import PLOTS

PLOT = PLOTS["aim"]
X0, Y0, X1, Y1 = PLOT
EYE_Z = ZG + EYE + 26       # a standing player's eye (origin + viewheight 26)
SIZE = 14                   # hit radius of a target, unless said
WALL_H = 384                # backstops and bay walls

# long rail
RD_X, RD_SPOT = X0 + 320, Y0 + 896
RD_HALF = 256
RD_FIRST, RD_STEP, RD_COUNT = 768, 512, 12        # 24 m, then 16 m more each: 200 m
RD_OFFSETS = [0, 96, -128, 160, -64, 128, -160, 64, -96, 192, -192, 0]
RD_END = RD_SPOT + RD_FIRST + RD_STEP * (RD_COUNT - 1) + 128
RD_UP = 4000
RD_SIZE, RD_GROW = 14, 2                          # 14 at 24 m, 2 more each: 36 at 200 m (O-34)

# run and rail (O-42: 200 m, 18 targets, 6 behind glass)
RR_X, RR_HALF = X0 + 1008, 352
RR_START = Y0 + 896
RR_FINISH = RR_START + 6400                       # 200 m
# (dx, dy from the start line, z above the floor, behind glass); the glass
# ones stand off the middle of the lane, where a runner (and the bot) goes
RR_TARGETS = [(-256, 448, 114, 0), (224, 832, 50, 0), (-208, 1216, 72, 1), (96, 1600, 200, 0),
              (288, 1920, 90, 0), (224, 2304, 120, 1), (-288, 2624, 50, 0), (128, 2944, 160, 0),
              (-224, 3328, 48, 1), (-96, 3648, 240, 0), (256, 3968, 70, 0), (208, 4352, 96, 1),
              (-160, 4672, 130, 0), (32, 4992, 300, 0), (-224, 5312, 140, 1), (224, 5632, 60, 1),
              (-192, 6528, 70, 0), (192, 6656, 130, 0)]
RR_LANE_END = RR_FINISH + 384
RR_BACKSTOP = RR_LANE_END + 64
# the glass case round a target (O-42): a front pane on the side the runner
# comes from, two side panes and a lid, open at the back. Inside it is 64
# wide, the front 32 before the target's centre, the open back 16 past it
# (the target's hit sphere, 14, is all inside), the lid 32 above it; the
# panes are 8 thick and reach down into the floor. From anywhere before the
# open back a shot has to cross a pane; from the lane past it the target
# shows through the opening.
GLASS_TEX = "oly/glass"
GLASS_IN, GLASS_T = 32, 8                          # inner half width, pane thickness
GLASS_FRONT, GLASS_BACK, GLASS_LID = 32, 16, 32
WALK = (X0 + 1408, Y0, X0 + 1536, Y1 - 384)

# the east column
CX = X0 + 2240
SPOT_PAD = 160

FL_SPOT = Y0 + 1280                                 # flick rail
FL_BAY = (CX - 640, FL_SPOT - 192, CX + 640, FL_SPOT + 704)
FL_RADIUS = 512
FL_Z = [50, 130, 50, 190, 50, 26, 50, 110, 50, 170, 50, 30, 50, 150, 50, 90]
FL_UP = 3000

LG_SPOT = FL_BAY[3] + 320                           # lightning tracking
LG_BAY = (CX - 640, LG_SPOT - 192, CX + 640, LG_SPOT + 768)
LG_Y = LG_SPOT + 448
LG_PATH = [(-320, 0, 50), (320, 0, 50), (96, 64, 110), (-256, 0, 80), (224, -64, 40), (-96, 0, 130)]
LG_SPEED, LG_UP = 300, 10000

RM_SPOT = LG_BAY[3] + 320                           # moving target (rockets)
RM_Y = RM_SPOT + 1024
RM_FIELD = (CX - 704, RM_Y - 320, CX + 704, RM_Y + 320)
RM_PATH = [(-576, 0), (576, 0), (192, 128), (-320, -128)]
RM_SPEED = 256
RM_SIZE = 24                                        # the ball (O-34: a rocket goes off on it)
RM_BACKSTOP = RM_FIELD[3] + 192

SK_SPOT = RM_BACKSTOP + 384                         # skeet
SK_HOUSE_Y, SK_HOUSE_X, SK_HOUSE = SK_SPOT + 256, 640, 128
SK_HOUSE_H = 96
SK_DISCS, SK_EVERY = 20, 2500

FT_SPOT = SK_SPOT + 1280                            # flying target
FT_PATH = [(-640, 512, 320), (0, 768, 576), (640, 512, 384), (320, 384, 640), (-320, 384, 448)]
FT_SPEED, FT_UP = 420, 30000
FT_SIZE = 20                                        # O-34: rockets too (their fuse is this size)

assert RD_END + 192 < Y1 and FT_SPOT + 768 < Y1 and CX + 704 < X1 and RD_X - RD_HALF > X0
assert RR_X + RR_HALF + 16 < WALK[0] and WALK[2] <= CX - 704
assert RR_X - RR_HALF - 16 >= RD_X + RD_HALF + 64 and RR_BACKSTOP + 64 <= Y1 - 128
assert len(RR_TARGETS) <= 24 and all(-RR_HALF + 64 <= t[0] <= RR_HALF - 64 for t in RR_TARGETS)
# a glass case leaves room to run past it on the side of the middle, and
# stands before the finish with room to turn round
assert all(abs(dx) - GLASS_IN - GLASS_T >= 128 and dy + 768 <= RR_FINISH - RR_START
           for dx, dy, z, g in RR_TARGETS if g)


def _floor(m, r, tex):
    """A paved floor, its top at ZG (8 above the grass)."""
    m.box(r[0], r[1], ZGRASS, r[2], r[3], ZG, tex, detail=True)


def _line(m, r):
    """A white marking on the grass, 4 proud like the park's border."""
    m.box(r[0], r[1], ZGRASS, r[2], r[3], ZG - 4, T["line"], detail=True)


def _wall(m, r, h=WALL_H, tex=None):
    m.box(r[0], r[1], ZGRASS, r[2], r[3], ZG + h, tex or T["facade"], detail=True)


def _spot(m, x, y, pad=True):
    """A shooting spot: a paved pad (unless it stands on a paved bay) with a
    white square where to stand."""
    if pad:
        _floor(m, (x - SPOT_PAD, y - SPOT_PAD, x + SPOT_PAD, y + SPOT_PAD), T["plaza"])
    m.box(x - 32, y - 32, ZG, x + 32, y + 32, ZG + 1, T["line"], detail=True)


def _glass_case(m, x, y, z):
    """A target's glass case (O-42), open at the back (north): front pane,
    side panes and lid, touching but not overlapping (no doubled glass)."""
    i, t, top = GLASS_IN, GLASS_T, z + GLASS_LID
    front, back = y - GLASS_FRONT, y + GLASS_BACK
    m.box(x - i - t, front - t, ZGRASS, x + i + t, front, top, GLASS_TEX, detail=True)
    for sx in (x - i - t, x + i):
        m.box(sx, front, ZGRASS, sx + t, back, top, GLASS_TEX, detail=True)
    m.box(x - i - t, front - t, top, x + i + t, back, top + t, GLASS_TEX, detail=True)


def _target(x, y, z, **kw):
    t = {"x": x, "y": y, "z": z, "size": SIZE}
    t.update(kw)
    return t


def _spawns(x, y):
    """Four spawns 144 behind a spot, so nobody starts on it."""
    return [{"x": x + dx, "y": y - 144, "z": ZG + EYE, "yaw": 90} for dx in (-96, -32, 32, 96)]


def _skeet_discs():
    """20 discs, left and right house in turn, each thrown a little
    differently (fixed: they are part of the station's id). The game deals
    these throws anew each round (O-49, OLY_TargetsVary), and reshapes the
    paths below inside the box their corners span."""
    discs = []
    for i in range(SK_DISCS):
        side = -1 if i % 2 == 0 else 1
        x0, z0 = CX + side * (SK_HOUSE_X - 32), ZG + SK_HOUSE_H + 16
        vx, vy, vz = -side * (380 + 40 * (i % 3)), 120 + 60 * (i % 5), 520 + 40 * (i % 4)
        # in the air until it comes back down to 16 above the grass
        t = (vz + math.sqrt(vz * vz + 2 * 800 * (z0 - 16))) / 800
        discs.append(_target(x0, SK_HOUSE_Y, z0, launch=[vx, vy, vz], delay=i * SK_EVERY, up=int(t * 1000)))
    return discs


def build(m):
    """The range's geometry, inside PLOT; returns its stations."""
    st = {}

    # long rail
    _spot(m, RD_X, RD_SPOT)
    for k in range(RD_COUNT):
        y = RD_SPOT + RD_FIRST + RD_STEP * k
        _line(m, (RD_X - RD_HALF, y - 8, RD_X + RD_HALF, y + 8))
    for x in (RD_X - RD_HALF - 16, RD_X + RD_HALF):
        _line(m, (x, RD_SPOT + SPOT_PAD, x + 16, RD_END))
    _wall(m, (RD_X - RD_HALF - 64, RD_END, RD_X + RD_HALF + 64, RD_END + 64))
    st["raildist"] = {
        "start": pt(RD_X, RD_SPOT, ZG, 90),
        "targets": [_target(RD_X + RD_OFFSETS[k], RD_SPOT + RD_FIRST + RD_STEP * k, EYE_Z, up=RD_UP,
                            size=RD_SIZE + RD_GROW * k)
                    for k in range(RD_COUNT)],
        "spawns": _spawns(RD_X, RD_SPOT)}

    # run and rail: the lane, its walls, the pen behind the start box
    back = RR_START - TRACK_BACK
    _floor(m, (RR_X - RR_HALF, back, RR_X + RR_HALF, RR_LANE_END), T["track"])
    for y in (RR_START - 16, RR_FINISH):
        m.box(RR_X - RR_HALF, y, ZG, RR_X + RR_HALF, y + 16, ZG + 1, T["line"], detail=True)
    for x in (RR_X - RR_HALF - 16, RR_X + RR_HALF):
        m.box(x, back - PEN_WALL, ZGRASS, x + 16, RR_LANE_END, ZG + PEN_HEIGHT, T["barrier"], detail=True)
        m.box(x, back - PEN_WALL, ZG + PEN_HEIGHT, x + 16, back + PEN_SIDE, ZG + PEN_CLIP, T["clip"], detail=True)
    m.box(RR_X - RR_HALF, back - PEN_WALL, ZGRASS, RR_X + RR_HALF, back, ZG + PEN_HEIGHT, T["barrier"], detail=True)
    m.box(RR_X - RR_HALF, back - PEN_WALL, ZG + PEN_HEIGHT, RR_X + RR_HALF, back, ZG + PEN_CLIP, T["clip"],
          detail=True)
    _wall(m, (RR_X - RR_HALF - 64, RR_BACKSTOP, RR_X + RR_HALF + 64, RR_BACKSTOP + 64))
    for dx, dy, z, glass in RR_TARGETS:
        if glass:
            _glass_case(m, RR_X + dx, RR_START + dy, ZG + z)
    st["runrail"] = {
        "start": pt(RR_X, RR_START, ZG, 90), "mark": pt(RR_X, RR_FINISH, ZG, 90), "width": RR_HALF,
        "back": TRACK_BACK,
        "targets": [_target(RR_X + dx, RR_START + dy, ZG + z) for dx, dy, z, glass in RR_TARGETS]}

    _floor(m, WALK, T["plaza"])

    # flick rail: a bay walled west, north and east; 16 places on a ring
    _floor(m, FL_BAY, T["plaza"])
    _spot(m, CX, FL_SPOT, False)
    _wall(m, (FL_BAY[0] - 64, FL_BAY[3], FL_BAY[2] + 64, FL_BAY[3] + 64))
    for x in (FL_BAY[0] - 64, FL_BAY[2]):
        _wall(m, (x, FL_BAY[1] + 128, x + 64, FL_BAY[3]))
    ring = []
    for k in range(16):
        a = math.radians(-75 + 10 * k)
        ring.append(_target(int(round(CX + FL_RADIUS * math.sin(a))), int(round(FL_SPOT + FL_RADIUS * math.cos(a))),
                            ZG + FL_Z[k], up=FL_UP))
    st["flickrail"] = {"start": pt(CX, FL_SPOT, ZG, 90), "targets": ring, "spawns": _spawns(CX, FL_SPOT)}

    # lightning tracking: a bay, the target moving across in front of its back wall
    _floor(m, LG_BAY, T["plaza"])
    _spot(m, CX, LG_SPOT, False)
    _wall(m, (LG_BAY[0] - 64, LG_BAY[3], LG_BAY[2] + 64, LG_BAY[3] + 64))
    for x in (LG_BAY[0] - 64, LG_BAY[2]):
        _wall(m, (x, LG_BAY[1] + 128, x + 64, LG_BAY[3]))
    p0 = LG_PATH[0]
    st["lgtrack"] = {
        "start": pt(CX, LG_SPOT, ZG, 90),
        "targets": [_target(CX + p0[0], LG_Y + p0[1], ZG + p0[2], up=LG_UP, speed=LG_SPEED,
                            path=[[CX + dx, LG_Y + dy, ZG + z] for dx, dy, z in LG_PATH[1:]])],
        "spawns": _spawns(CX, LG_SPOT)}

    # moving target: the ball rolls on a paved field, a backstop behind it
    _spot(m, CX, RM_SPOT)
    _floor(m, RM_FIELD, T["plaza"])
    _wall(m, (RM_FIELD[0] - 64, RM_BACKSTOP, RM_FIELD[2] + 64, RM_BACKSTOP + 64), 256)
    z = ZG + RM_SIZE
    st["rocketmove"] = {
        "start": pt(CX, RM_SPOT, ZG, 90),
        "targets": [_target(CX + RM_PATH[0][0], RM_Y + RM_PATH[0][1], z, size=RM_SIZE, speed=RM_SPEED,
                            path=[[CX + dx, RM_Y + dy, z] for dx, dy in RM_PATH[1:]])],
        "spawns": _spawns(CX, RM_SPOT)}

    # skeet: two houses throw the discs across the field in front
    _spot(m, CX, SK_SPOT)
    for side in (-1, 1):
        hx = CX + side * SK_HOUSE_X
        m.box(hx - SK_HOUSE // 2, SK_HOUSE_Y - SK_HOUSE // 2, ZGRASS, hx + SK_HOUSE // 2, SK_HOUSE_Y + SK_HOUSE // 2,
              ZG + SK_HOUSE_H, T["barrier"], top=T["facade"], detail=True)
    st["skeet"] = {"start": pt(CX, SK_SPOT, ZG, 90),
                   "targets": _skeet_discs(), "spawns": _spawns(CX, SK_SPOT)}

    # flying target: loops above the open field to the north
    _spot(m, CX, FT_SPOT)
    p0 = FT_PATH[0]
    st["flyingtarget"] = {
        "start": pt(CX, FT_SPOT, ZG, 90),
        "targets": [_target(CX + p0[0], FT_SPOT + p0[1], ZG + p0[2], size=FT_SIZE, up=FT_UP, speed=FT_SPEED,
                            path=[[CX + dx, FT_SPOT + dy, ZG + z] for dx, dy, z in FT_PATH[1:]])],
        "spawns": _spawns(CX, FT_SPOT)}
    return st


def plan(rect, text):
    white, wall, paved = "#ffffff", "#e9e7e2", "#bdb8ae"
    rect((RD_X - RD_HALF, RD_SPOT, RD_X + RD_HALF, RD_END), "#a9cf8a", None, "#fff")
    for k in range(RD_COUNT):
        y = RD_SPOT + RD_FIRST + RD_STEP * k
        rect((RD_X - RD_HALF, y - 8, RD_X + RD_HALF, y + 8), white)
    rect((RD_X - RD_HALF - 64, RD_END, RD_X + RD_HALF + 64, RD_END + 64), wall, None, "#777")
    text(RD_X, RD_SPOT - 300, "Tiro largo")
    rect((RR_X - RR_HALF, RR_START - TRACK_BACK, RR_X + RR_HALF, RR_LANE_END), "#c0503a")
    rect((RR_X - RR_HALF - 64, RR_BACKSTOP, RR_X + RR_HALF + 64, RR_BACKSTOP + 64), wall, None, "#777")
    for dx, dy, z, glass in RR_TARGETS:
        x, y = RR_X + dx, RR_START + dy
        if glass:  # the case, open at the back (north)
            rect((x - GLASS_IN - GLASS_T, y - GLASS_FRONT - GLASS_T, x + GLASS_IN + GLASS_T, y + GLASS_BACK),
                 "#cfe8f5", None, "#5a9fc0")
        rect((x - 16, y - 16, x + 16, y + 16), "#3a66cc")
    text(RR_X, RR_START - 300, "Correr y rail")
    rect(WALK, paved)
    for bay in (FL_BAY, LG_BAY):
        rect(bay, paved, None, "#777")
    rect(RM_FIELD, paved)
    rect((RM_FIELD[0] - 64, RM_BACKSTOP, RM_FIELD[2] + 64, RM_BACKSTOP + 64), wall, None, "#777")
    for side in (-1, 1):
        hx = CX + side * SK_HOUSE_X
        rect((hx - 64, SK_HOUSE_Y - 64, hx + 64, SK_HOUSE_Y + 64), "#2a4f9f")
    for y, name in ((FL_SPOT, "Flick"), (LG_SPOT, "LG"), (RM_SPOT, "Cohetes"), (SK_SPOT, "Skeet"),
                    (FT_SPOT, "Blanco volante")):
        rect((CX - 32, y - 32, CX + 32, y + 32), white, None, "#333")
        text(CX + 360, y, name)
