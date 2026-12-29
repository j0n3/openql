"""The stadium bowl: the oval track with its 8 lanes, the stands, the
roof, the floodlights, and the track events' stations (100 m time trial and
sprint in lanes 1-4, 100 m hurdles in lanes 5-8 on the south straight)."""
import math

from .kit import *

# The oval: every ring is the set of points at distance r from the segment
# (-HALF_STRAIGHT, 0)-(HALF_STRAIGHT, 0): two straights and two half circles.
HALF_STRAIGHT = 2304      # straights are 144 m
R_INFIELD = 2048          # infield radius: 128 m wide, 272 m long
LANE_W, LANES_N = 80, 8
R_TRACK = R_INFIELD + LANE_W * LANES_N
R_APRON = R_TRACK + 128
R_BARRIER = R_APRON + 32
TIER_D, TIER_H, TIERS_N, TIER_Z0 = 96, 40, 16, 64
R_TIERS = R_BARRIER + TIER_D * TIERS_N
R_CONCOURSE = R_TIERS + 192
R_WALL = R_CONCOURSE + 64
Z_CONCOURSE = TIER_Z0 + TIER_H * (TIERS_N - 1)
Z_WALL = 1120             # top of the facade
R_ROOF_IN = R_BARRIER + 256  # the roof reaches over most of the tiers
Z_ROOF_IN = 1248          # rises towards the field
ROOF_T = 16
Z_MAST = 1600
CURVE_SEGS = 24           # per half circle
STRAIGHT_SEGS = 6

# the plaza round the stadium: where the map's sky walls stood before the
# Olympic park (O-28) moved them out
HX0, HX1 = -(HALF_STRAIGHT + R_WALL + 1216), HALF_STRAIGHT + R_WALL + 1216
HY0, HY1 = -(R_WALL + 1408), R_WALL + 1408
HULL = (HX0, HY0, HX1, HY1)
WALL = 64
FLOOD_D = R_WALL + 1184   # the floodlight towers, from the oval's segment: past the slide lap (O-44)

# south straight: 100 m in lanes 1-4, 100 m hurdles in lanes 5-8
SP_START, SP_FINISH = -1600, 1600
SP_Y = (-(R_INFIELD + 4 * LANE_W), -R_INFIELD)
HU_Y = (-R_TRACK, -(R_INFIELD + 4 * LANE_W))
HU_HURDLES = [SP_START + 416 + 272 * k for k in range(10)]   # 13 m to the first, then every 8.5 m
HU_HEIGHT = 32                           # above step height (18): it has to be jumped
TRACK_PEN_X = SP_START - TRACK_BACK      # the start boxes' back wall, across all 8 lanes


# ---------------------------------------------------------------- the oval
def ring_samples():
    """Sample stations round the oval, anticlockwise from the east end of the
    south straight: (centre x, normal x, normal y, regular). A point of ring r
    is (cx + r*nx, r*ny). Every ring uses the same stations, so neighbouring
    bands share their vertices. The south straight is also cut at the sprint
    start and finish lines; regular stations carry masts and pilasters."""
    L = HALF_STRAIGHT
    s = []
    for k in range(CURVE_SEGS):                       # east half circle, -90 .. +90 degrees
        a = math.radians(-90 + 180 * k / CURVE_SEGS)
        s.append((L, math.cos(a), math.sin(a), True))
    for k in range(STRAIGHT_SEGS):                    # north straight, east to west
        s.append((L - 2 * L * k / STRAIGHT_SEGS, 0.0, 1.0, True))
    for k in range(CURVE_SEGS):                       # west half circle, 90 .. 270 degrees
        a = math.radians(90 + 180 * k / CURVE_SEGS)
        s.append((-L, math.cos(a), math.sin(a), True))
    south = [(-L + 2 * L * k / STRAIGHT_SEGS, True) for k in range(STRAIGHT_SEGS)]
    south += [(x, False) for x in (SP_START - 16, SP_START, SP_FINISH, SP_FINISH + 16)]
    for x, regular in sorted(south):                  # south straight, west to east
        s.append((x, 0.0, -1.0, regular))
    return s


SAMPLES = ring_samples()


def at(smp, r, tangent=0.0):
    cx, nx, ny, _ = smp
    return (cx + r * nx - tangent * ny, r * ny + tangent * nx)


def band(k, ra, rb):
    """Quad of segment k between rings ra < rb."""
    s0, s1 = SAMPLES[k], SAMPLES[(k + 1) % len(SAMPLES)]
    return [at(s0, ra), at(s1, ra), at(s1, rb), at(s0, rb)]


def segment_kind(k):
    """'line' for the start and finish line segments of the south straight."""
    s0, s1 = SAMPLES[k], SAMPLES[(k + 1) % len(SAMPLES)]
    if s0[2] == -1.0 and s1[2] == -1.0 and s1[0] - s0[0] == 16:
        return "line"
    return "track"


def build_oval(m):
    nseg = len(SAMPLES)
    # track: lanes with white lines on every lane edge
    edges = [R_INFIELD + LANE_W * i for i in range(LANES_N + 1)]
    for k in range(nseg):
        kind = segment_kind(k)
        r = R_INFIELD
        for i, e in enumerate(edges):
            lo, hi = (e, e + 4) if i == 0 else ((e - 4, e) if i == LANES_N else (e - 2, e + 2))
            if lo > r:
                m.prism(band(k, r, lo), ZGRASS, ZG, T["track"], top=T["line"] if kind == "line" else T["track"])
            m.prism(band(k, lo, hi), ZGRASS, ZG, T["track"], top=T["line"])
            r = hi
        m.prism(band(k, R_TRACK, R_APRON), ZGRASS, ZG, T["apron"])
        # low wall between the field and the stands
        m.prism(band(k, R_APRON, R_BARRIER), ZGRASS, ZG + 48, T["barrier"], top=T["facade"])
        for t in range(TIERS_N):
            ra = R_BARRIER + TIER_D * t
            seat = T["seat_alt"] if t % 5 == 4 else T["seat"]
            m.prism(band(k, ra, ra + TIER_D), ZGRASS, TIER_Z0 + TIER_H * t, T["stands"], top=seat)
        m.prism(band(k, R_TIERS, R_CONCOURSE), ZGRASS, Z_CONCOURSE, T["stands"])
        # concourse rail and the facade
        m.prism(band(k, R_TIERS, R_TIERS + 16), Z_CONCOURSE, Z_CONCOURSE + 40, T["facade"])
        m.prism(band(k, R_CONCOURSE, R_WALL), ZGRASS, Z_WALL, T["facade"])
        # sunshade roof: one tilted panel per segment, slits between panels
        s0, s1 = SAMPLES[k], SAMPLES[(k + 1) % nseg]
        chord = math.dist(at(s0, R_WALL), at(s1, R_WALL))
        if chord > 96:
            f = 12 / chord
            a = [at(s0, R_WALL), at(s1, R_WALL), at(s1, R_ROOF_IN), at(s0, R_ROOF_IN)]
            p = [lerp(a[0], a[1], f), lerp(a[0], a[1], 1 - f), lerp(a[3], a[2], 1 - f), lerp(a[3], a[2], f)]
            zb = [Z_WALL, Z_WALL, Z_ROOF_IN, Z_ROOF_IN]
            m.prism(p, zb, [z + ROOF_T for z in zb], T["canopy"])
    # masts, ribs, stays and pilasters at the regular stations
    for k, smp in enumerate(SAMPLES):
        if not smp[3]:
            continue
        w = 24
        # pilaster on the outer face, up past the facade
        m.prism([at(smp, R_WALL, -w), at(smp, R_WALL, w), at(smp, R_WALL + 48, w), at(smp, R_WALL + 48, -w)],
                ZGRASS, Z_WALL + 64, T["facade"])
        # mast on the facade
        m.prism([at(smp, R_CONCOURSE, -w), at(smp, R_CONCOURSE, w), at(smp, R_WALL, w), at(smp, R_WALL, -w)],
                Z_WALL, Z_MAST, T["tower"])
        # rib under the roof, from the facade to the roof's edge
        rib = [at(smp, R_WALL, -12), at(smp, R_WALL, 12), at(smp, R_ROOF_IN, 12), at(smp, R_ROOF_IN, -12)]
        zt = [Z_WALL, Z_WALL, Z_ROOF_IN, Z_ROOF_IN]
        m.prism(rib, [z - 32 for z in zt], zt, T["tower"])
        # stay from the mast head down to the roof's edge
        stay = [at(smp, R_CONCOURSE + 16, -6), at(smp, R_CONCOURSE + 16, 6), at(smp, R_ROOF_IN, 6),
                at(smp, R_ROOF_IN, -6)]
        zs = [Z_MAST - 24, Z_MAST - 24, Z_ROOF_IN + ROOF_T, Z_ROOF_IN + ROOF_T]
        m.prism(stay, zs, [z + 12 for z in zs], T["tower"])


def build_hurdles(m):
    """Posts on the lane lines and a bar, lanes 5-8."""
    for hx in HU_HURDLES:
        for i in range(4, 8):
            y0 = -(R_INFIELD + LANE_W * (i + 1)) + 6
            y1 = -(R_INFIELD + LANE_W * i) - 6
            m.box(hx, y0, ZG, hx + 6, y0 + 6, ZG + HU_HEIGHT - 6, T["rail"], detail=True)
            m.box(hx, y1 - 6, ZG, hx + 6, y1, ZG + HU_HEIGHT - 6, T["rail"], detail=True)
            m.box(hx, y0, ZG + HU_HEIGHT - 6, hx + 6, y1, ZG + HU_HEIGHT, T["hurdle"], detail=True)


def build_floodlights(m):
    """Floodlight towers outside the stadium, on the diagonals: outside the
    slide lap (O-44, slide.py), which runs round the facade."""
    for sxn in (-1, 1):
        for syn in (-1, 1):
            d = FLOOD_D
            tx = sxn * (HALF_STRAIGHT + d * math.cos(math.radians(45)))
            ty = syn * d * math.sin(math.radians(45))
            m.prism(octagon(tx, ty, 64), ZGRASS, ZG + 1920, T["tower"])
            m.box(int(tx) - 192, int(ty) - 32, ZG + 1920, int(tx) + 192, int(ty) + 32, ZG + 2112, T["tower"],
                  bottom=T["lamp"], detail=True)


def build_intermission(m):
    m.entity("info_player_intermission", origin="0 %d 1500" % -(R_WALL - 300), angles="22 90 0")


TRACK_PEN = (TRACK_PEN_X, (-R_TRACK, -R_INFIELD))


def stations():
    return {
        "hurdles": {"start": pt(SP_START, sum(HU_Y) // 2), "mark": pt(SP_FINISH, sum(HU_Y) // 2),
                    "width": (HU_Y[1] - HU_Y[0]) // 2 - 16, "back": TRACK_BACK},
        "timetrial": {"start": pt(SP_START, sum(SP_Y) // 2), "mark": pt(SP_FINISH, sum(SP_Y) // 2),
                      "width": (SP_Y[1] - SP_Y[0]) // 2 - 16, "back": TRACK_BACK},
    }
