"""The basement (z -704 .. -64), under the infield and the track: the
corridor down from the lobby's ramp, the aim room (unused), the lava room
with the ice platform that shrinks (icefall), and ten lanes of colour
platforms over lava (platforms; platform_levels.json, from design_levels.py)."""
import json
import os

from .kit import *
from .infield import STAIRWELL

X0, X1 = -3584, 3584
Y0, Y1 = -2560, 2560
CORRIDOR = (-3456, -1408, 3200, -896)
LANDING = (-3456, -1408, -3200, -768)
AIM = (-2816, -832, -1280, 512)
ICE = (-1024, -832, 512, 512)
# colour platforms: ten levels, one lane each; four south of the corridor,
# six north. Every lane starts on a ledge by a hall at its west end.
with open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "platform_levels.json")) as _f:
    LEVELS = json.load(_f)
PLAT_LANE_W, PLAT_LANE_WALL = 224, 32
PLAT_LANES_X = (-2944, 3456)
LEDGE = 256
SOUTH_Y0, NORTH_Y0 = -2496, 960


def _lane(y0, k):
    y = y0 + k * (PLAT_LANE_W + PLAT_LANE_WALL)
    return (PLAT_LANES_X[0], y, PLAT_LANES_X[1], y + PLAT_LANE_W)


PLAT_LANES = [_lane(SOUTH_Y0, k) for k in range(4)] + [_lane(NORTH_Y0, k) for k in range(6)]
assert len(PLAT_LANES) == len(LEVELS)
PASSAGE = (-3200, -896, -2944, 960)        # beside the ramp, up to the north hall
HALL_N = (-3456, 960, -2944, 2496)         # where levels 5-10 start
HALL_S = (-3456, -2496, -2944, -1408)      # where levels 1-4 start
DOORS = [(-2176, -896, -1920, -832), (-512, -896, -256, -832)]
BASEMENT_OPEN = [STAIRWELL, LANDING, CORRIDOR, AIM, ICE, PASSAGE, HALL_N, HALL_S] + PLAT_LANES + DOORS
ICE_CENTER = (-256, 0)
ICE_HALF = [128, 192, 256, 320]            # centre piece, then rings outwards
ICE_TOP = -448


def build_basement(m, hull):
    # solid rock under the whole map except the rooms
    fill(m, hull, BASEMENT_OPEN, ZB, ZG - 64, lambda x, y: T["rock"])
    m.ramp(STAIRWELL[0], STAIRWELL[2], STAIRWELL[1], STAIRWELL[3], ZB, ZG, T["lobby"])

    # lava room: lava over the floor, a ledge by the door, a floating ice platform
    ledge = ICE[1] + 192
    m.box(ICE[0], ledge, ZB, ICE[2], ICE[3], ZB + 16, T["lava"], detail=True)
    m.box(ICE[0], ICE[1], ZB, ICE[2], ledge, ZB + 16, T["basefloor"], detail=True)
    # the platform: a fixed centre and rings (func_door, targetname oly_shrinkN,
    # outermost first) that the game sinks into the lava during an elimination
    cx, cy = ICE_CENTER

    def square_ring(a, b):  # the area between half sizes b (inside) and a (outside)
        if b == 0:
            return [(-a, -a, a, a)]
        return [(-a, b, a, a), (-a, -a, a, -b), (-a, -b, -b, b), (b, -b, a, b)]

    for k in range(len(ICE_HALF)):
        outer, inner = ICE_HALF[k], ICE_HALF[k - 1] if k else 0
        brushes = None if k == 0 else []
        for (x0, y0, x1, y1) in square_ring(outer, inner):
            m.box(cx + x0, cy + y0, ICE_TOP - 32, cx + x1, cy + y1, ICE_TOP - 2, T["ice"], entity=brushes, detail=True)
            m.box(cx + x0, cy + y0, ICE_TOP - 2, cx + x1, cy + y1, ICE_TOP, T["slick"], entity=brushes, detail=True)
        if k:
            m.entity("func_door", brushes, targetname="oly_shrink%d" % (len(ICE_HALF) - k), angle="-2",
                     lip="-240", speed="60", wait="100000")
    pad = []
    # O-60: the pad image once, centred (world aligned it showed four quarter rings); plain sides
    m.box(-320, ICE[1] + 32, ZB + 16, -192, ICE[1] + 160, ZB + 32, T["basefloor"],
          top=fitted(T["jumppad"], -320, ICE[1] + 32, -192, ICE[1] + 160, JUMPPAD_PX), detail=True)
    m.box(-320, ICE[1] + 32, ZB + 32, -192, ICE[1] + 160, ZB + 96, T["trigger"], entity=pad)
    m.entity("trigger_push", pad, target="ice_top")
    m.entity("target_position", targetname="ice_top", origin="-256 0 -300")

    # colour platforms: one lane per level, ten platforms in lava placed where
    # a strafe-jumper at the level's speed lands (see design_levels.py). The
    # lane walls keep levels apart.
    pz = ZB + 48                                   # ledge and platform tops, 32 above the lava
    series = []
    plats = []
    for k, (lane, lv) in enumerate(zip(PLAT_LANES, LEVELS)):
        lx0, ly0, lx1, ly1 = lane
        lcy = (ly0 + ly1) // 2
        spawn_x = lx0 + LEDGE // 2                 # the simulation's x = 0
        size = lv["size"]
        m.box(lx0, ly0, ZB, lx0 + 32, ly1, ZB + 16, T["basefloor"], detail=True)     # two steps up to the ledge
        m.box(lx0 + 32, ly0, ZB, lx0 + 64, ly1, ZB + 32, T["basefloor"], detail=True)
        m.box(lx0 + 64, ly0, ZB, lx0 + LEDGE, ly1, pz, T["basefloor"], detail=True)   # start ledge
        m.box(lx0 + LEDGE, ly0, ZB, lx1, ly1, ZB + 16, T["lava"], detail=True)
        boxes = []
        for c in lv["centres"]:
            x0, y0 = spawn_x + c - size // 2, lcy - size // 2
            m.box(x0, y0, ZB + 16, x0 + size, y0 + size, pz, lv["texture"], detail=True)  # a pillar out of the lava
            boxes.append([x0, y0, pz - 1, x0 + size, y0 + size, pz])
            plats.append((k, x0, lcy, size))
        assert boxes[-1][3] < lx1 - 64, "level %d does not fit its lane" % lv["level"]
        series.append({"name": lv["name"], "start": {"x": spawn_x, "y": lcy, "z": pz + EYE, "yaw": 0},
                       "plats": boxes})

    for r in [CORRIDOR, AIM, ICE, LANDING, PASSAGE, HALL_N, HALL_S] + PLAT_LANES:
        for lx in range(r[0] + 192, r[2], 384):
            for ly in range(r[1] + 192, r[3], 384):
                m.entity("light", origin="%d %d %d" % (lx, ly, ZG - 160), light="350")
    return series, plats


def stations(series):
    return {
        "platforms": {"start": series[0]["start"], "series": series},
        "icefall": {"start": pt(ICE_CENTER[0], ICE_CENTER[1], ICE_TOP, 90)},
    }
