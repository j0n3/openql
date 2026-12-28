#!/usr/bin/env python3
"""Olympics stadium (prototype): writes oly_stadium.map and the station file.

One big map that hosts every event, so the server never changes map. The
stadium is an oval bowl in the middle of an open plaza; the outer walls of
the map are sky, so they cannot be seen.

  ground floor (open sky)              basement (z -704 .. -64)
  - 400 m style oval track, 8 lanes    - corridor along the map
    (100 m sprint in lanes 1-4 and     - aim room
    100 m hurdles in lanes 5-8 on the  - lava room with an ice platform
    south straight)                      that shrinks
  - infield: lobby with spawns and     - ten levels of colour platforms
    the stairs down (west), long jump,   over lava (platform_levels.json,
    jump pad long jump, strafe jump      from design_levels.py)
    lane, rocket high jump zone with a
    height scale (east)
  - stands all round: tiers, concourse,
    facade, cantilevered sunshade roof
    on masts, floodlight towers

Units: 32 per metre. Only stock Quake Live images are used; the few shaders
of our own (scripts/oly_stadium.shader) tint or reuse them.

    python3 gen_stadium.py OUTDIR
"""
import json
import math
import os
import sys

# ---------------------------------------------------------------- textures
T = {
    "caulk": "common/caulk",
    "sky": "oly/sky",
    "grass": "ct_ct3ctf2/grass",
    "plaza": "base_floor/concrete",
    "lobby": "base_floor/clang_floor",
    "track": "oly/track",
    "line": "common/white",
    "sand": "oly/sand",
    "apron": "base_floor/concrete",
    "stands": "base_floor/concretefloor1",
    "seat": "oly/seat_blue",
    "seat_alt": "oly/seat_white",
    "barrier": "oly/paint_blue",
    "facade": "oly/paint_white",
    "canopy": "oly/canopy",
    "rock": "base_wall/basewall03",
    "basefloor": "base_floor/metfloor1",
    "ceiling": "base_wall/basewall02",
    "band_a": "base_trim/cautionstripes_01",
    "band_b": "base_wall/bluemetal2",
    "lava": "liquids/lavahell",
    "ice": "base_wall/chrome_env",
    "slick": "common/slick",
    "trigger": "common/trigger",
    "jumppad": "sfx/bouncepad01_block17",
    "hurdle": "base_trim/cautionstripes_01",
    "rail": "base_trim/border11",
    "tower": "base_support/support1shiny",
    "clip": "common/clip",
    "lamp": "base_light/ceil1_38",
}

# ---------------------------------------------------------------- layout
ZB = -704                 # basement floor
ZG = 0                    # top of tracks and paved areas; grass is 8 lower
ZGRASS = ZG - 8
ZSKY = 4096
DETAIL = 0x8000000         # content flag: detail brushes do not split the BSP
EYE = 24                  # a standing player's origin is 24 units above the floor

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

# map bounds: plaza round the stadium; the walls and the lid are sky
HX0, HX1 = -(HALF_STRAIGHT + R_WALL + 1216), HALF_STRAIGHT + R_WALL + 1216
HY0, HY1 = -(R_WALL + 1408), R_WALL + 1408
HULL = (HX0, HY0, HX1, HY1)
WALL = 64

# infield, west to east. Lanes run along +x.
LOBBY = (-3840, -1280, -3200, 1280)
STAIRWELL = (-3456, -768, -3200, 768)    # ramp down to the basement (kept from the first layout)
LANE_X0 = -3136
# O-24: each run-up is closed behind its start by a pen (pen()): a wall across
# the back and a short one down each side, with playerclip above it, so no
# run-up is longer than chosen here. The game checks the same start areas
# (the station's "back"), for whoever goes round a wall.
LJ_RUNUP = 1280      # long jump, back wall to the take-off line: 40 m, the athletics runway (4-5 hops)
PJ_RUNUP = 640       # jump pad long jump: 20 m; the pad sets the speed, the run only has to reach it
START_BACK = 64      # runways: the start flag stands this far in front of the back wall
TRACK_BACK = 96      # 100 m, hurdles, time trial: a 3 m start box behind the start line
PEN_WALL, PEN_SIDE, PEN_HEIGHT, PEN_CLIP = 16, 48, 64, 256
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

# south straight: 100 m in lanes 1-4, 100 m hurdles in lanes 5-8
SP_START, SP_FINISH = -1600, 1600
SP_Y = (-(R_INFIELD + 4 * LANE_W), -R_INFIELD)
HU_Y = (-R_TRACK, -(R_INFIELD + 4 * LANE_W))
HU_HURDLES = [SP_START + 416 + 272 * k for k in range(10)]   # 13 m to the first, then every 8.5 m
HU_HEIGHT = 32                           # above step height (18): it has to be jumped
TRACK_PEN_X = SP_START - TRACK_BACK      # the start boxes' back wall, across all 8 lanes


class MapWriter:
    def __init__(self):
        self.world = []
        self.entities = []

    # brush from its vertices; faces are given as vertex index triples
    @staticmethod
    def _brush(verts, faces, tex, detail=False):
        cx = sum(v[0] for v in verts) / len(verts)
        cy = sum(v[1] for v in verts) / len(verts)
        cz = sum(v[2] for v in verts) / len(verts)
        lines = ["{"]
        for (ia, ib, ic), t in zip(faces, tex):
            a, b, c = verts[ia], verts[ib], verts[ic]
            # q3map2: normal = (c - a) x (b - a), and it must point out of the brush
            u = [c[i] - a[i] for i in range(3)]
            v = [b[i] - a[i] for i in range(3)]
            n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
            if n[0] * (cx - a[0]) + n[1] * (cy - a[1]) + n[2] * (cz - a[2]) > 0:
                b, c = c, b
            lines.append("( %d %d %d ) ( %d %d %d ) ( %d %d %d ) %s 0 0 0 0.5 0.5 %d 0 0"
                         % (a[0], a[1], a[2], b[0], b[1], b[2], c[0], c[1], c[2], t, DETAIL if detail else 0))
        lines.append("}")
        return "\n".join(lines)

    def box(self, x0, y0, z0, x1, y1, z1, tex, top=None, bottom=None, entity=None, detail=False):
        assert x0 < x1 and y0 < y1 and z0 < z1, (x0, y0, z0, x1, y1, z1)
        v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
             (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        faces = [(0, 1, 2), (4, 5, 6), (0, 1, 5), (1, 2, 6), (2, 3, 7), (3, 0, 4)]
        tex = [bottom or tex, top or tex, tex, tex, tex, tex]
        b = self._brush(v, faces, tex, detail)
        (entity if entity is not None else self.world).append(b)

    def prism(self, poly, zb, zt, tex, top=None, bottom=None, detail=True):
        """Convex polygon (x, y) extruded from zb to zt. zb and zt may be lists, one
        height per vertex, for sloped tops and bottoms; the caller keeps them planar."""
        n = len(poly)
        zb = zb if isinstance(zb, list) else [zb] * n
        zt = zt if isinstance(zt, list) else [zt] * n
        v = [(int(round(x)), int(round(y)), z) for (x, y), z in zip(poly, zb)]
        v += [(int(round(x)), int(round(y)), z) for (x, y), z in zip(poly, zt)]
        faces = [(0, 1, 2), (n, n + 1, n + 2)] + [(i, (i + 1) % n, n + i) for i in range(n)]
        self.world.append(self._brush(v, faces, [bottom or tex, top or tex] + [tex] * n, detail))

    def pyramid(self, poly, zb, apex, tex):
        n = len(poly)
        v = [(int(round(x)), int(round(y)), zb) for x, y in poly] + [apex]
        faces = [(0, 1, 2)] + [(i, (i + 1) % n, n) for i in range(n)]
        self.world.append(self._brush(v, faces, [tex] * (n + 1), True))

    def ramp(self, x0, x1, ylow, yhigh, zlow, zhigh, tex):
        """Wedge rising from (ylow, zlow) to (yhigh, zhigh), full height at yhigh."""
        v = [(x0, ylow, zlow), (x1, ylow, zlow), (x1, yhigh, zlow), (x0, yhigh, zlow),
             (x0, yhigh, zhigh), (x1, yhigh, zhigh)]
        faces = [(0, 1, 2), (0, 1, 5), (2, 3, 4), (0, 3, 4), (1, 2, 5)]
        self.world.append(self._brush(v, faces, [tex] * 5))

    def entity(self, classname, brushes=None, **keys):
        self.entities.append((classname, keys, brushes or []))

    def write(self, path, worldkeys):
        out = ["// generated by gen_stadium.py: edit the script, not this file", "{",
               '"classname" "worldspawn"']
        out += ['"%s" "%s"' % kv for kv in worldkeys.items()]
        out += self.world
        out.append("}")
        for cls, keys, brushes in self.entities:
            out += ["{", '"classname" "%s"' % cls]
            out += ['"%s" "%s"' % (k, val) for k, val in keys.items()]
            out += brushes
            out.append("}")
        with open(path, "w") as f:
            f.write("\n".join(out) + "\n")


def inside(px, py, r):
    return r[0] <= px < r[2] and r[1] <= py < r[3]


def fill(m, bounds, holes, z0, z1, tex_of, top_of=None, edges=()):
    """Fill the rectangle bounds between z0 and z1, leaving holes open.

    The area is cut on every hole and edge into cells; tex_of(x, y) and
    top_of(x, y) give each cell's textures. Cells in a row that share
    textures are merged into one brush."""
    xs = {bounds[0], bounds[2]}
    ys = {bounds[1], bounds[3]}
    for r in list(holes) + list(edges):
        for x in (r[0], r[2]):
            if bounds[0] < x < bounds[2]:
                xs.add(x)
        for y in (r[1], r[3]):
            if bounds[1] < y < bounds[3]:
                ys.add(y)
    xs, ys = sorted(xs), sorted(ys)
    for j in range(len(ys) - 1):
        run = None
        for i in range(len(xs) - 1):
            cx, cy = (xs[i] + xs[i + 1]) / 2, (ys[j] + ys[j + 1]) / 2
            solid = not any(inside(cx, cy, h) for h in holes)
            key = (tex_of(cx, cy), top_of(cx, cy) if top_of else None) if solid else None
            if run and run[1] == key:
                run[2] = xs[i + 1]
                continue
            if run and run[1]:
                m.box(run[0], ys[j], z0, run[2], ys[j + 1], z1, run[1][0], top=run[1][1])
            run = [xs[i], key, xs[i + 1]]
        if run and run[1]:
            m.box(run[0], ys[j], z0, run[2], ys[j + 1], z1, run[1][0], top=run[1][1])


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


def lerp(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)


def octagon(cx, cy, r):
    return [(cx + r * math.cos(math.radians(22.5 + 45 * i)), cy + r * math.sin(math.radians(22.5 + 45 * i)))
            for i in range(8)]


# ---------------------------------------------------------------- basement
# (unchanged from the first layout; it lies under the infield and the track)
X0, X1 = -3584, 3584
Y0, Y1 = -2560, 2560
CORRIDOR = (-3456, -1408, 3200, -896)
LANDING = (-3456, -1408, -3200, -768)
AIM = (-2816, -832, -1280, 512)
ICE = (-1024, -832, 512, 512)
# colour platforms: ten levels, one lane each; four south of the corridor,
# six north. Every lane starts on a ledge by a hall at its west end.
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "platform_levels.json")) as _f:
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


def build_basement(m):
    # solid rock under the whole map except the rooms
    fill(m, HULL, BASEMENT_OPEN, ZB, ZG - 64, lambda x, y: T["rock"])
    m.ramp(STAIRWELL[0], STAIRWELL[2], STAIRWELL[1], STAIRWELL[3], ZB, ZG, T["lobby"])

    # lava room: lava over the floor, a ledge by the door, a floating ice platform
    ledge = ICE[1] + 192
    m.box(ICE[0], ledge, ZB, ICE[2], ICE[3], ZB + 16, T["lava"])
    m.box(ICE[0], ICE[1], ZB, ICE[2], ledge, ZB + 16, T["basefloor"])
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
            m.box(cx + x0, cy + y0, ICE_TOP - 32, cx + x1, cy + y1, ICE_TOP - 2, T["ice"], entity=brushes)
            m.box(cx + x0, cy + y0, ICE_TOP - 2, cx + x1, cy + y1, ICE_TOP, T["slick"], entity=brushes)
        if k:
            m.entity("func_door", brushes, targetname="oly_shrink%d" % (len(ICE_HALF) - k), angle="-2",
                     lip="-240", speed="60", wait="100000")
    pad = []
    m.box(-320, ICE[1] + 32, ZB + 16, -192, ICE[1] + 160, ZB + 32, T["jumppad"])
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
        m.box(lx0, ly0, ZB, lx0 + 32, ly1, ZB + 16, T["basefloor"])     # two steps up to the ledge
        m.box(lx0 + 32, ly0, ZB, lx0 + 64, ly1, ZB + 32, T["basefloor"])
        m.box(lx0 + 64, ly0, ZB, lx0 + LEDGE, ly1, pz, T["basefloor"])   # start ledge
        m.box(lx0 + LEDGE, ly0, ZB, lx1, ly1, ZB + 16, T["lava"])
        boxes = []
        for c in lv["centres"]:
            x0, y0 = spawn_x + c - size // 2, lcy - size // 2
            m.box(x0, y0, ZB + 16, x0 + size, y0 + size, pz, lv["texture"])  # a pillar out of the lava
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


# ---------------------------------------------------------------- build
def pen(m, back, y0, y1):
    """O-24: closes a run-up (along +x, y0 to y1 wide) behind x = back: a
    painted wall across the back and a short one down each side, and
    playerclip above them so nobody jumps over."""
    for x0, wy0, x1, wy1 in ((back - PEN_WALL, y0 - PEN_WALL, back, y1 + PEN_WALL),
                             (back, y0 - PEN_WALL, back + PEN_SIDE, y0),
                             (back, y1, back + PEN_SIDE, y1 + PEN_WALL)):
        m.box(x0, wy0, ZGRASS, x1, wy1, ZG + PEN_HEIGHT, T["barrier"], detail=True)
        m.box(x0, wy0, ZG + PEN_HEIGHT, x1, wy1, ZG + PEN_CLIP, T["clip"], detail=True)


PENS = [(LJ_BACK, LJ_Y), (PJ_BACK, PJ_Y), (SJ_BACK, SJ_Y), (TRACK_PEN_X, (-R_TRACK, -R_INFIELD))]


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


def build(outdir):
    m = MapWriter()

    # hull: sky all round and above, rock below
    m.box(HX0 - WALL, HY0 - WALL, ZB - WALL, HX1 + WALL, HY1 + WALL, ZB, T["caulk"], top=T["basefloor"])
    m.box(HX0 - WALL, HY0 - WALL, ZSKY, HX1 + WALL, HY1 + WALL, ZSKY + WALL, T["sky"])
    m.box(HX0 - WALL, HY0 - WALL, ZB, HX0, HY1 + WALL, ZSKY, T["sky"])
    m.box(HX1, HY0 - WALL, ZB, HX1 + WALL, HY1 + WALL, ZSKY, T["sky"])
    m.box(HX0, HY0 - WALL, ZB, HX1, HY0, ZSKY, T["sky"])
    m.box(HX0, HY1, ZB, HX1, HY1 + WALL, ZSKY, T["sky"])

    # ground slab: grass everywhere (its underside is the basement ceiling)
    fill(m, HULL, [STAIRWELL], ZG - 64, ZGRASS, lambda x, y: T["ceiling"], lambda x, y: T["grass"])
    series, plats = build_basement(m)

    # infield: runways, pits and pads are 8 units proud of the grass
    def paved(x, y):
        for r, t in INFIELD_PAVED:
            if inside(x, y, r):
                return t
        return None

    for r, _ in INFIELD_PAVED:
        fill_region(m, r, [STAIRWELL] if r is LOBBY else [], [q for q, _ in INFIELD_PAVED if q is not r], paved)

    build_oval(m)

    # hurdles: posts on the lane lines and a bar, lanes 5-8
    for hx in HU_HURDLES:
        for i in range(4, 8):
            y0 = -(R_INFIELD + LANE_W * (i + 1)) + 6
            y1 = -(R_INFIELD + LANE_W * i) - 6
            m.box(hx, y0, ZG, hx + 6, y0 + 6, ZG + HU_HEIGHT - 6, T["rail"], detail=True)
            m.box(hx, y1 - 6, ZG, hx + 6, y1, ZG + HU_HEIGHT - 6, T["rail"], detail=True)
            m.box(hx, y0, ZG + HU_HEIGHT - 6, hx + 6, y1, ZG + HU_HEIGHT, T["hurdle"], detail=True)

    for back, (y0, y1) in PENS:
        pen(m, back, y0, y1)

    # jump pad long jump: the pad is part of the runway, the trigger sits on it
    trig = []
    m.box(PJ_PAD[0], PJ_PAD[1], ZG, PJ_PAD[2], PJ_PAD[3], ZG + 16, T["trigger"], entity=trig)
    m.entity("trigger_push", trig, target="pj_apex")
    m.entity("target_position", targetname="pj_apex",
             origin="%d %d %d" % (PJ_PAD[2] + PJ_APEX[0], sum(PJ_Y) // 2, ZG + EYE + PJ_APEX[1]))

    # rocket high jump: a free standing height scale, a band every 2 m (64 u) up to 48 m
    sx0, sy0, sx1, sy1 = RJ_SCALE
    for k in range(24):
        m.box(sx0, sy0, ZG + 64 * k, sx1, sy1, ZG + 64 * (k + 1), T["band_a"] if k % 2 == 0 else T["band_b"], detail=True)
    m.box(sx1, sy0 - 32, ZG, sx1 + 48, sy0, ZG + 1600, T["tower"], detail=True)
    m.box(sx1, sy1, ZG, sx1 + 48, sy1 + 32, ZG + 1600, T["tower"], detail=True)
    m.box(sx1, sy0, ZG, sx1 + 32, sy1, ZG + 1536, T["facade"], detail=True)

    # sunshades over the lobby
    for ux, uy in ((-3776, -768), (-3776, 768), (-3520, -1088), (-3520, 1088)):
        m.box(ux - 6, uy - 6, ZG, ux + 6, uy + 6, ZG + 136, T["tower"], detail=True)
        m.pyramid(octagon(ux, uy, 128), ZG + 128, (ux, uy, ZG + 176), T["canopy"])

    # floodlight towers outside the stadium, on the diagonals
    for sxn in (-1, 1):
        for syn in (-1, 1):
            d = R_WALL + 512
            tx = sxn * (HALF_STRAIGHT + d * math.cos(math.radians(45)))
            ty = syn * d * math.sin(math.radians(45))
            m.prism(octagon(tx, ty, 64), ZGRASS, ZG + 1920, T["tower"])
            m.box(int(tx) - 192, int(ty) - 32, ZG + 1920, int(tx) + 192, int(ty) + 32, ZG + 2112, T["tower"],
                  bottom=T["lamp"], detail=True)

    # spawns in the lobby, facing the field
    for sx, sys_ in [(-3648, y) for y in (-1024, -640, -256, 256, 640, 1024)] + \
                    [(-3328, y) for y in (-1152, -960, 960, 1152)]:
        m.entity("info_player_deathmatch", origin="%d %d %d" % (sx, sys_, ZG + 32), angle="0")
    m.entity("info_player_intermission", origin="0 %d 1500" % -(R_WALL - 300), angles="22 90 0")

    m.write(os.path.join(outdir, "oly_stadium.map"),
            {"message": "Olympics Stadium (prototype)", "_ambient": "24", "_lightmapscale": "2",
             "gridsize": "256 256 256"})

    # stations: points are standing positions (floor + 24), yaw is the direction of travel
    def pt(x, y, z=ZG, yaw=0):
        return {"x": x, "y": y, "z": z + EYE, "yaw": yaw}

    stations = {"stations": {
        "longjump": {"start": pt(LJ_BACK + START_BACK, sum(LJ_Y) // 2), "mark": pt(LJ_LINE, sum(LJ_Y) // 2),
                     "width": (LJ_Y[1] - LJ_Y[0]) // 2, "back": START_BACK},
        "padjump": {"start": pt(PJ_BACK + START_BACK, sum(PJ_Y) // 2), "mark": pt(PJ_LINE, sum(PJ_Y) // 2),
                    "width": (PJ_Y[1] - PJ_Y[0]) // 2, "back": START_BACK},
        "hurdles": {"start": pt(SP_START, sum(HU_Y) // 2), "mark": pt(SP_FINISH, sum(HU_Y) // 2),
                    "width": (HU_Y[1] - HU_Y[0]) // 2 - 16, "back": TRACK_BACK},
        "strafejump": {"start": pt(SJ_START, sum(SJ_Y) // 2), "mark": pt(SJ_GATE, sum(SJ_Y) // 2), "width": 192,
                       "back": START_BACK},
        "timetrial": {"start": pt(SP_START, sum(SP_Y) // 2), "mark": pt(SP_FINISH, sum(SP_Y) // 2),
                      "width": (SP_Y[1] - SP_Y[0]) // 2 - 16, "back": TRACK_BACK},
        "platforms": {"start": series[0]["start"], "series": series},
        "icefall": {"start": pt(ICE_CENTER[0], ICE_CENTER[1], ICE_TOP, 90)},
    }}
    os.makedirs(os.path.join(outdir, "olympics", "maps"), exist_ok=True)
    with open(os.path.join(outdir, "olympics", "maps", "oly_stadium.json"), "w") as f:
        json.dump(stations, f, indent=2)
    os.makedirs(os.path.join(outdir, "scripts"), exist_ok=True)
    with open(os.path.join(outdir, "scripts", "oly_stadium.shader"), "w") as f:
        f.write(SHADERS)
    os.makedirs(os.path.join(outdir, "textures", "oly"), exist_ok=True)
    for name, rgb in FLAG_BODIES.items():
        write_tga(os.path.join(outdir, "textures", "oly", name + ".tga"), rgb)

    write_plan(os.path.join(outdir, "oly_stadium_plan.svg"), plats)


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
            m.box(xs[i], ys[j], ZGRASS, xs[i + 1], ys[j + 1], ZG, t, detail=True)


# Our own shaders: tints and a brighter sun over stock images. They ship in
# the pk3 as scripts/oly_stadium.shader; q3map2 reads them from the build dir.
SHADERS = """// generated by gen_stadium.py
textures/oly/sky
{
	qer_editorimage env/phantq3dm5/solarium_ft.jpg
	surfaceparm sky
	surfaceparm noimpact
	surfaceparm nolightmap
	surfaceparm nodlight
	q3map_lightImage env/phantq3dm5/solarium_ft.jpg
	q3map_sunExt 1 0.97 0.9 30 135 55 2 16
	q3map_skyLight 56 4
	skyparms env/phantq3dm5/solarium - -
	nopicmip
}

textures/oly/track
{
	qer_editorimage textures/ct_cure/white.tga
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/ct_cure/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen const ( 0.59 0.15 0.11 )
	}
}

textures/oly/sand
{
	qer_editorimage textures/ct_cure/white.tga
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/ct_cure/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen const ( 0.75 0.62 0.40 )
	}
}
"""
# Tints are the wanted colour divided by the light. Tuned for the engine
# default r_mapOverBrightBits 2: sun 30, skylight 56 and _ambient 24 give the
# track about 145,38,30 on screen (V-11 on Titan), with nothing clipping and
# opengl1 and opengl2 alike (V-08, R-01). Twice that light clips to white at
# the default (V-10); with r_mapOverBrightBits 1 every map, this one too,
# comes out half as bright.
for _name, _rgb in (("seat_blue", "0.27 0.55 1.0"), ("seat_white", "0.85 0.85 0.87"),
                    ("paint_blue", "0.2 0.4 0.8"), ("paint_white", "0.85 0.85 0.83"),
                    ("canopy", "0.9 0.88 0.84")):
    SHADERS += """
textures/oly/%s
{
	qer_editorimage textures/ct_cure/white.tga
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/ct_cure/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen const ( %s )
	}
}
""" % (_name, _rgb)

# The flags the game draws itself (OLY_FLAG_SHADER, OLY_FLAG_WHITE_SHADER in
# code/game/bg_public.h): the long jump landing flag (O-18) and the station
# markers (O-19). The stock r_flag3/d_flag3 shaders are additive and
# see-through; these are solid cards with the stock outline on top.
# Fullbright, like the stock flags. On maps without them the game keeps the
# stock flag (trap_R_RegisterShader gives 0).
#
# O-20, how they avoid the overbright clip: the screen is the framebuffer
# times 2^r_overBrightBits (FBO blit or gamma ramp), and "rgbGen const" and
# "rgbGen identity" are not scaled down for it (ComputeColors, tr_shade.c in
# both renderers), so at the default 1 bit a const 0.92 white clips and an
# outline blended over it stays above 0.5 and clips too. "rgbGen
# identityLighting" is tr.identityLight = 1/2^bits, so a stage drawn with it
# lands on screen at its texel colour whatever the bits: the body colour is a
# tiny texture of our own (FLAG_BODIES, written by write_tga).
#
# The stock outline, models/flag3/flag3 (white), has alpha of at most 132 of
# 255, so one "blendFunc blend" only covers half the body. Each outline is
# drawn twice, which leaves 0.48^2 = 23% of the body under the line's centre:
# about 245,197,193 on red, and about 53 grey on white (darkened by
# GL_ZERO GL_ONE_MINUS_SRC_ALPHA, which needs no colour at all).
FLAG_BODIES = {"flag_red_body": (217, 18, 13), "flag_white_body": (235, 235, 235)}

SHADERS += """
textures/oly/flag_red
{
	qer_editorimage textures/oly/flag_red_body.tga
	cull none
	nopicmip
	{
		map textures/oly/flag_red_body.tga
		rgbGen identityLighting
	}
	{
		map models/flag3/flag3.tga
		blendFunc blend
		rgbGen identityLighting
	}
	{
		map models/flag3/flag3.tga
		blendFunc blend
		rgbGen identityLighting
	}
}

textures/oly/flag_white
{
	qer_editorimage textures/oly/flag_white_body.tga
	cull none
	nopicmip
	{
		map textures/oly/flag_white_body.tga
		rgbGen identityLighting
	}
	{
		map models/flag3/flag3.tga
		blendFunc GL_ZERO GL_ONE_MINUS_SRC_ALPHA
		rgbGen identity
	}
	{
		map models/flag3/flag3.tga
		blendFunc GL_ZERO GL_ONE_MINUS_SRC_ALPHA
		rgbGen identity
	}
}
"""


def write_tga(path, rgb, size=8):
    """A solid uncompressed 24-bit TGA, size x size."""
    header = bytes([0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, size, 0, size, 0, 24, 0])
    with open(path, "wb") as f:
        f.write(header + bytes([rgb[2], rgb[1], rgb[0]]) * (size * size))


def write_plan(path, plats):
    """Top view of both floors, to review the layout without the game."""
    S = 0.05  # pixels per unit on the ground floor
    W, H = (HX1 - HX0) * S, (HY1 - HY0) * S
    SB = 0.1  # basement
    WB, HB = (X1 - X0) * SB, (Y1 - Y0) * SB
    pad = 40
    width = int(max(W, WB) + 2 * pad + 380)
    height = int(H + HB + 3 * pad + 40)
    out = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" font-family="Helvetica" '
           'font-size="12">' % (width, height),
           '<rect width="100%" height="100%" fill="#f4f1ea"/>']

    def poly(pts, oy, ox0, oy1, s, fill, stroke="none"):
        p = " ".join("%.1f,%.1f" % (pad + (x - ox0) * s, oy + (oy1 - y) * s) for x, y in pts)
        out.append('<polygon points="%s" fill="%s" stroke="%s" stroke-width="0.6"/>' % (p, fill, stroke))

    def text(x, y, oy, ox0, oy1, s, t, color="#222", size=12):
        out.append('<text x="%.1f" y="%.1f" text-anchor="middle" fill="%s" font-size="%d">%s</text>'
                   % (pad + (x - ox0) * s, oy + (oy1 - y) * s + 4, color, size, t))

    def rect(r, oy, ox0, oy1, s, fill, label=None, stroke="none"):
        poly([(r[0], r[1]), (r[2], r[1]), (r[2], r[3]), (r[0], r[3])], oy, ox0, oy1, s, fill, stroke)
        if label:
            text((r[0] + r[2]) / 2, (r[1] + r[3]) / 2, oy, ox0, oy1, s, label)

    g = pad + 20
    G = (g, HX0, HY1, S)
    out.append('<text x="%d" y="%d" font-size="16" font-weight="bold">Planta baja - %d x %d m</text>'
               % (pad, g - 8, (HX1 - HX0) // 32, (HY1 - HY0) // 32))
    rect(HULL, *G, "#9cc27a")

    def ring(r):
        return [at(s, r) for s in SAMPLES]

    poly(ring(R_WALL), *G, "#e9e7e2", "#777")
    poly(ring(R_CONCOURSE), *G, "#c9c4ba")
    poly(ring(R_TIERS), *G, "#5a7fcf")
    poly(ring(R_BARRIER), *G, "#2a4f9f")
    poly(ring(R_APRON), *G, "#bdb8ae")
    poly(ring(R_TRACK), *G, "#c0503a")
    poly(ring(R_INFIELD), *G, "#7fb35a")
    for k in range(len(SAMPLES)):
        if segment_kind(k) == "line":
            poly(band(k, R_INFIELD, R_TRACK), *G, "#fff")
    for smp in SAMPLES:
        if smp[3]:
            a, b = at(smp, R_ROOF_IN), at(smp, R_WALL)
            out.append('<line x1="%.1f" y1="%.1f" x2="%.1f" y2="%.1f" stroke="#eee" stroke-width="1"/>'
                       % (pad + (a[0] - HX0) * S, g + (HY1 - a[1]) * S, pad + (b[0] - HX0) * S, g + (HY1 - b[1]) * S))
    for r, t in reversed(INFIELD_PAVED):
        rect(r, *G, {T["lobby"]: "#b9c4cf", T["jumppad"]: "#3a8f3a", T["line"]: "#fff", T["track"]: "#c0503a",
                     T["sand"]: "#ead9a8", T["apron"]: "#bdb8ae"}[t])
    for r in PIT_MARKS:  # too thin to fill at this scale: drawn as lines
        x = pad + ((r[0] + r[2]) / 2 - HX0) * S
        out.append('<line x1="%.1f" y1="%.1f" x2="%.1f" y2="%.1f" stroke="#fff" stroke-width="%.1f"/>'
                   % (x, g + (HY1 - r[3]) * S, x, g + (HY1 - r[1]) * S, 0.8 if r[2] - r[0] > PIT_MARK_THIN else 0.3))
    rect(STAIRWELL, *G, "#8a8f96")
    rect(RJ_SCALE, *G, "#222")
    for hx in HU_HURDLES:
        rect((hx, HU_Y[0], hx + 12, HU_Y[1]), *G, "#f0c020")
    for back, (y0, y1) in PENS:  # the start pens (O-24)
        for r in ((back - PEN_WALL, y0 - PEN_WALL, back, y1 + PEN_WALL), (back, y0 - PEN_WALL, back + PEN_SIDE, y0),
                  (back, y1, back + PEN_SIDE, y1 + PEN_WALL)):
            rect(r, *G, "#2a4f9f")
    text(-3520, 1500, *G, "Vestíbulo")
    text(-1000, sum(LJ_Y) / 2, *G, "Longitud")
    text(-2500, sum(PJ_Y) / 2, *G, "Jump pad")
    text(500, sum(SJ_Y) / 2, *G, "Strafe jump")
    text(2300, -1216, *G, "Cohete")
    text(0, -2208, *G, "100 m", "#fff", 10)
    text(0, -2528, *G, "Vallas", "#fff", 10)
    text(0, R_TIERS - 600, *G, "Gradas con cubierta", "#fff")

    b = g + H + pad + 20
    B = (b, X0, Y1, SB)
    out.append('<text x="%d" y="%d" font-size="16" font-weight="bold">Sótano (z -704 a -64), bajo el '
               'centro del estadio</text>' % (pad, b - 8))
    rect((X0, Y0, X1, Y1), *B, "#7d776d")
    for r in [STAIRWELL, LANDING, CORRIDOR, PASSAGE, HALL_N, HALL_S] + DOORS:
        rect(r, *B, "#c9c4ba")
    rect(CORRIDOR, *B, "#c9c4ba", "Pasillo")
    rect(STAIRWELL, *B, "#8a8f96")
    rect(AIM, *B, "#b9c4cf", "Sala de puntería")
    rect(ICE, *B, "#e0703a", "Lava")
    for k, hs in enumerate(reversed(ICE_HALF)):
        rect((ICE_CENTER[0] - hs, ICE_CENTER[1] - hs, ICE_CENTER[0] + hs, ICE_CENTER[1] + hs), *B,
             ["#bfe3ef", "#cbe9f2", "#d6eef5", "#eef8fb"][k], "Hielo" if k == len(ICE_HALF) - 1 else None)
    colours = {"white": "#f8f8f8", "yellow": "#e8d23a", "orange": "#e8902a", "green": "#3aa83a", "teal": "#2aa8a0",
               "blue": "#3a66cc", "pink": "#e07ab8", "red": "#cc3333", "gold": "#c8a030", "black": "#222"}
    for lane, lv in zip(PLAT_LANES, LEVELS):
        rect(lane, *B, "#e0703a")
        rect((lane[0], lane[1], lane[0] + LEDGE, lane[3]), *B, "#c9c4ba")
        text(lane[0] + 60, (lane[1] + lane[3]) / 2, *B, str(lv["level"]), "#222", 10)
    for k, x, y, size in plats:
        rect((x, y - size // 2, x + size, y + size // 2), *B, colours.get(LEVELS[k]["name"], "#999"))

    lx = pad + max(W, WB) + 30
    notes = ["Escala: 1 m = 32 unidades", "",
             "Óvalo: rectas de %d m, centro de %d x %d m," % (2 * HALF_STRAIGHT // 32,
                                                           (2 * HALF_STRAIGHT + 2 * R_INFIELD) // 32,
                                                           2 * R_INFIELD // 32),
             "%d calles rojas de %.1f m" % (LANES_N, LANE_W / 32), "",
             "Recta sur: 100 m en calles 1-4,", "vallas en calles 5-8", "",
             "Gradas: %d filas, cubierta de toldos" % TIERS_N, "sobre mástiles con tirantes", "",
             "Muros exteriores y techo: cielo", "", "Rampa del vestíbulo baja al sótano",
             "Hielo: centro fijo y 3 anillos que", "se hunden en la lava", "",
             "Plataformas: 10 niveles, superar uno", "desbloquea el siguiente", ""] + [
             "%2d %-6s +%d%%, plataforma %d, huecos %d-%d" % (lv["level"], lv["name"], lv["level"], lv["size"],
                                                          min(lv["gaps"]), max(lv["gaps"]))
             for lv in LEVELS]
    for k, t in enumerate(notes):
        out.append('<text x="%d" y="%d">%s</text>' % (lx, g + 20 + 18 * k, t))
    out.append("</svg>")
    with open(path, "w") as f:
        f.write("\n".join(out))


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out, exist_ok=True)
    build(out)
    print("wrote", os.path.join(out, "oly_stadium.map"))
