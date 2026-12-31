"""O-57: the bobsleigh, an ice chute down from a start tower, on the park's
second row (plots 2 and 3, park.PLOTS["bobsleigh"]).

You start on the tower's top, push off into a wide U-shaped chute of ice
(textures/oly/ice, surfaceparm slick: the rink's ice) and gravity does the
rest: on slick ground Quake's walk move adds gravity and lays the velocity
along the floor, so a slope pulls you down it, about g sin(slope). The run
winds down to the ground through banked curves, a closed tube, bumps, a
jump over a lava gap and lava holes to dodge, to a finish line at ground
level and a concrete run-off. First to the finish (lowest time) wins.

    the course (COURSE): straights and arcs, each with its drop; the arcs
    are banked (the whole U turns about its centre line, the outer side up),
    eased in and out over BANK_EASE segments. The U's section (profile()):
    a flat floor FLOOR wide, a rounded corner of radius CORNER each side and
    a wall up to WALL_H, so a fast sled rides up the outer corner and the
    wall, which leans in over it on a banked curve (a lip): nothing throws
    anyone out. Playerclip stands on both rims up to CLIP_H; the tube has a
    roof (a half circle over the walls).

    holes: lava pits in one half of the floor; the floor beside each is
    whole. The jump: a kicker at the end of a straight, a lava gap across
    the whole chute, and the landing lower down. Lava (the frame,
    g_oly_ev_course.c): back to the last checkpoint passed, still, and the
    clock runs on (as the obstacle course's falls).

Everything in the chute is detail. Numbers: docs/olympics/BACKLOG.md (O-57)
and bobsim.c (the game's pmove on these very brushes).
"""
import math

from .kit import *
from .circuit import gate

# ---------------------------------------------------------------- the section
FLOOR = 448          # the flat floor's width
CORNER = 192         # the rounded corners' radius (3 facets of 30 degrees each)
CORNER_FACETS = 3
WALL_H = 384         # the walls' tops above the floor
HALF = FLOOR // 2 + CORNER   # the U's half width at the walls (416: 26 m wide)
F2 = FLOOR // 2
THICK = 32           # every facet is a slab this thick behind its surface
CLIP_H = 768         # playerclip on both rims, this high
ROOF_FACETS = 6      # the tube's roof: a half circle over the walls
BANK_EASE = 768      # units to ease the bank in and out over, at each end of an arc
ARC_STEP = 4.0       # degrees per arc segment at most (each crease costs a little speed)
PIT = 160            # lava pits: the lava's top this far under the floor
LAVA = 32            # the lava's depth (on a solid bottom)
ENTITY_BRUSHES = 384  # the chute's brushes per func_static (build)
LIGHTMAP_SCALE = 2    # the chute's luxels are this many times 16 units (q3map2 _lightmapscale): light time

T_ICE = T["ice_slick"]
T_OUT = T["barrier"]          # the chute's outside: blue paint
T_LIP = T["facade"]           # the rims' tops: white
T_GRIP = T["apron"]           # start platform and run-off: concrete, grip
T_TUBE = T["facade"]          # the tube's outside
T_BUMP = "oly/bob_bump"       # the mounds: orange, slick (shaders.py)

# ---------------------------------------------------------------- where
from .park import PLOTS, arrival  # noqa: E402

PLOT = PLOTS["bobsleigh"]
PX0, PY0, PX1, PY1 = PLOT
MARGIN = 96                   # the chute's outer edge stays this far inside the plot

LEG_Y = (PY1 - 640, PY1 - 2576, PY1 - 4512, PY1 - 6448)   # the four legs, north to south, east-west
HAIRPIN = 968                 # their 180 degree bends' radius (half a leg spacing)
LEG_E = PX1 - MARGIN - HALF - 48 - HAIRPIN   # the east bends' centres (x)
LEG_W = PX0 + MARGIN + HALF + 48 + HAIRPIN   # the west bend's centre (x)
START = (PX0 + 720, LEG_Y[0])  # the start line on the tower, facing east
START_YAW = 0.0
BOX = 96                      # the start box behind the line (TRACK_BACK)
PLATFORM = 384                # the tower's top behind the line (the box and room to stand)
RUNOFF = 512                  # concrete after the finish line
FINISH_X = PX0 + 1216         # the finish line on the last leg (going west)
S_BEND = 1600                 # the legs' S bends: radius

# The course, piece by piece from the start line:
#   ("S", length, drop, {features})                          a straight
#   ("X", x, drop, {features})                               a straight up to x (along the way)
#   ("A", radius, degrees (+ left), drop, bank, {features})  an arc; bank in degrees
# Features (distances from the piece's start; u to the left of the way, the
# floor is -FLOOR/2 .. FLOOR/2):
#   "holes": [(s0, s1, u0, u1)]   a lava pit under that part of the floor (a fifth item, +1 or -1: the side
#                                 the bot's line takes past it, when either would do)
#   "bumps": [(s, u0, u1)]        an orange mound BUMP high and BUMP_L long to dodge
#   "jump": (s, gap)              a kicker KICK high ending at s, a lava gap
#                                 across the chute, the landing JUMP_DROP lower
#   "tube": True                  a roof over it
#   "cp": [s]                     checkpoints (gates) here (an arc's: fractions of it)
EDGE_HOLE = 128               # holes at the floor's edge: this wide; the middle stays whole
MID_HOLE = 96                 # a hole in the middle: half this wide each side of the centre line
BUMP, BUMP_L = 56, 448        # the mounds: up and down again over BUMP_L
KICK, JUMP_DROP = 40, 160     # the jump
LEFT, RIGHT, MID = (F2 - EDGE_HOLE, F2), (-F2, -F2 + EDGE_HOLE), (-MID_HOLE, MID_HOLE)
BUMP_LEFT, BUMP_RIGHT = (16, F2), (-F2, -16)


def _s_bend(deg, drop, radius=1408):
    return [("A", radius, deg, drop / 3, 0, {}), ("A", radius, -2 * deg, drop / 3, 0, {"cp": [0.5]}),
            ("A", radius, deg, drop / 3, 0, {})]


COURSE = [
    # leg 1, east: the push-off, an S bend, two mounds
    ("S", 1024, 300, {"cp": [384]}),
] + _s_bend(14, 90) + [
    ("X", LEG_E, 300, {"bumps": [(384, *BUMP_RIGHT), (1152, *BUMP_LEFT)], "cp": [768]}),
    ("A", HAIRPIN, -180, 120, 34, {"cp": [0.5]}),                     # right, to the west
    # leg 2, west: a hole at each edge (the first on the hairpin's outside): the middle is the line
    ("X", LEG_W, 360, {"holes": [(1664, 2048, *LEFT), (2432, 2816, *RIGHT)], "cp": [512, 2240]}),
    ("A", HAIRPIN, 180, 200, 34, {"tube": True, "cp": [0.25, 0.75]}),  # the tube: left, to the east
    # leg 3, east: the jump over the lava gap, a mound
    ("X", LEG_E, 420, {"jump": (1408, 288), "bumps": [(2368, *BUMP_LEFT)], "cp": [1984]}),
    ("A", HAIRPIN, -180, 120, 34, {"cp": [0.5]}),                     # right, to the west
    # leg 4, west: a hole in the middle (either side; the bot keeps left, where the hairpin left it), a mound
    # on the right, the finish
    ("X", FINISH_X, 360, {"holes": [(1664, 2048, *MID, 1)], "bumps": [(2944, *BUMP_RIGHT)], "cp": [640, 2432]}),
]


# ---------------------------------------------------------------- geometry
def profile(hl=WALL_H, hr=WALL_H, roof=False):
    """The U's section from the left rim round to the right one: (u, h), u
    to the left of the way, h above the floor (unbanked), the walls hl and hr
    high. With roof (the tube, walls WALL_H), the roof's half circle over
    the walls follows, back to the left rim. Also each facet's kind: "wall",
    "corner", "floor" or "roof"."""
    pts = [(HALF, hl), (HALF, CORNER)]
    for k in range(1, CORNER_FACETS + 1):
        a = math.radians(90 - 90 * k / CORNER_FACETS)
        pts.append((FLOOR / 2 + CORNER * math.sin(a), CORNER - CORNER * math.cos(a)))
    pts += [(-u, h) for u, h in reversed(pts)]
    pts[-1] = (-HALF, hr)
    kinds = ["wall"] + ["corner"] * CORNER_FACETS + ["floor"] + ["corner"] * CORNER_FACETS + ["wall"]
    if roof:
        for k in range(1, ROOF_FACETS):
            a = math.radians(180 * k / ROOF_FACETS)
            pts.append((-HALF * math.cos(a), WALL_H + HALF * math.sin(a)))
        pts.append(pts[0])
        kinds += ["roof"] * ROOF_FACETS
    return pts, kinds


RIM_L, RIM_R = 0, 2 * (CORNER_FACETS + 2) - 1     # the rims' indices in a profile
BANK_MAX = 34                 # the hairpins' bank: the outer wall is OUTER_EXTRA higher there
OUTER_EXTRA = 512


class Station:
    """A cross-section of the course: the floor's height at its inner edge
    (at the centre line where it is not banked), the way (heading, degrees),
    the bank (degrees, + lifts the left side) and the distance from the
    start line. A bank turns the section about the inner floor edge, as a
    banked road: the inside stays where it is and the outside rises, so the
    low inner edge never climbs where the bank eases out (a slow sled would
    be trapped in the dip)."""

    def __init__(self, s, x, y, z, yaw, bank):
        self.s, self.x, self.y, self.z, self.yaw, self.bank = s, x, y, z, yaw, bank

    def world(self, u, h):
        c, s_ = math.cos(math.radians(self.bank)), math.sin(math.radians(self.bank))
        up = -F2 if self.bank > 0 else F2   # the pivot: the inner floor edge
        u2, h2 = up + (u - up) * c - h * s_, h * c + (u - up) * s_
        lx, ly = -math.sin(math.radians(self.yaw)), math.cos(math.radians(self.yaw))
        return (self.x + u2 * lx, self.y + u2 * ly, self.z + h2)

    def section(self, roof=False):
        """profile() for this station: on a bank each wall goes up to WALL_H
        over the inner floor edge, the outer one OUTER_EXTRA higher at
        BANK_MAX (in between, in proportion)."""
        if roof or not self.bank:
            return profile(roof=roof)
        c, s_ = math.cos(math.radians(self.bank)), math.sin(math.radians(self.bank))
        up = -F2 if self.bank > 0 else F2
        extra = OUTER_EXTRA * min(1.0, abs(self.bank) / BANK_MAX)
        tops = []
        for u, outer in ((HALF, self.bank > 0), (-HALF, self.bank < 0)):
            want = WALL_H + (extra if outer else 0)
            tops.append(max(CORNER + 64, (want - (u - up) * s_) / c))
        return profile(tops[0], tops[1])

class Segment:
    """The course between two stations, with what it carries: "floor" False
    over a gap, a hole (side), the tube, grip (concrete), a kicker."""

    def __init__(self, a, b, **kw):
        self.a, self.b = a, b
        self.floor = kw.get("floor", True)
        self.hole = kw.get("hole")      # (u0, u1): the floor's part over lava
        self.bump = kw.get("bump")      # (u0, u1, height at a, height at b): a mound's slope
        self.tube = kw.get("tube", False)
        self.grip = kw.get("grip", False)


def _bank_ease(k, n, bank, ease):
    t = min(1.0, k / ease, (n - k) / ease)
    return bank * (1 - math.cos(math.pi * t)) / 2


def course():
    """The stations and segments of the whole course, the checkpoints
    (stations) and the start height. Built from z 0 and lifted at the end so
    the finish's floor is at ZG."""
    x, y, yaw = float(START[0]), float(START[1]), START_YAW
    z, s = 0.0, 0.0
    sts = [Station(0, x, y, z, yaw, 0)]
    segs, cps = [], []

    def add(nx, ny, nz, nyaw, bank, **kw):
        nonlocal x, y, z, yaw, s
        s += math.hypot(nx - x, ny - y)
        st = Station(s, nx, ny, nz, nyaw, bank)
        segs.append(Segment(sts[-1], st, **kw))
        sts.append(st)
        x, y, z, yaw = nx, ny, nz, nyaw

    for piece in COURSE:
        if piece[0] in "SX":
            _, length, drop, f = piece
            if piece[0] == "X":
                length = (length - x) / math.cos(math.radians(yaw))
            tube = f.get("tube", False)
            dx, dy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            z0, s0, x0, y0 = z, s, x, y
            holes, bumps, jump = f.get("holes", []), f.get("bumps", []), f.get("jump")
            cuts = {0.0, float(length)}
            for h in holes:
                cuts.update((float(h[0]), float(h[1])))
            for bs, _, _ in bumps:
                cuts.update((bs - BUMP_L / 2, float(bs), bs + BUMP_L / 2))
            if jump:
                cuts.update((jump[0] - 256.0, float(jump[0]), float(jump[0] + jump[1])))
            cuts.update(float(c) for c in f.get("cp", []))
            assert max(cuts) <= length, (piece, length)   # every feature on its straight
            cuts = sorted(cuts)

            def zat(t, after_gap=True):
                h = z0 - drop * t / length
                if jump and jump[0] - 256 <= t <= jump[0]:
                    h += KICK * (t - (jump[0] - 256)) / 256
                elif jump and t > jump[0] and after_gap:
                    h -= JUMP_DROP
                return h

            for c0, c1 in zip(cuts, cuts[1:]):
                mid = (c0 + c1) / 2
                hole = next((tuple(h[2:]) for h in holes if h[0] <= mid <= h[1]), None)
                bump = None
                for bs, u0, u1 in bumps:
                    if bs - BUMP_L / 2 <= mid <= bs + BUMP_L / 2:
                        rise = BUMP * 2 / BUMP_L
                        bump = (u0, u1, rise * (BUMP_L / 2 - abs(c0 - bs)), rise * (BUMP_L / 2 - abs(c1 - bs)))
                gapped = bool(jump) and jump[0] < mid < jump[0] + jump[1]
                add(x0 + dx * c1, y0 + dy * c1, zat(c1), yaw, 0, floor=not gapped, hole=hole, bump=bump,
                    tube=tube)
                if c1 in f.get("cp", []):
                    cps.append(sts[-1])
        else:
            _, radius, deg, drop, bank, f = piece
            tube = f.get("tube", False)
            n = int(math.ceil(abs(deg) / ARC_STEP))
            ease = 0
            if bank:   # segments to ease the bank over: BANK_EASE long, at most a third of the arc each end
                n = max(n, 6)
                ease = min(max(2, int(math.ceil(BANK_EASE / (radius * math.radians(abs(deg)) / n)))), n // 3)
            sign = 1 if deg > 0 else -1
            # the centre of the arc: radius to the left (left turn) or right
            cx = x - sign * radius * math.sin(math.radians(yaw))
            cy = y + sign * radius * math.cos(math.radians(yaw))
            a0 = math.atan2(y - cy, x - cx)
            z0, yaw0 = z, yaw
            # a left turn lifts the right (outer) side: bank negative
            outer = -sign * bank
            for k in range(1, n + 1):
                a = a0 + math.radians(deg) * k / n
                nx, ny = cx + radius * math.cos(a), cy + radius * math.sin(a)
                add(nx, ny, z0 - drop * k / n, yaw0 + deg * k / n, _bank_ease(k, n, outer, ease) if ease else 0, tube=tube)
                for c in f.get("cp", []):
                    if k == int(round(c * n)):
                        cps.append(sts[-1])
    # the finish line, the run-off, and the heights
    lift = -z
    for st in sts:
        st.z += lift
    return sts, segs, cps, lift


STATIONS, SEGMENTS, CHECKPOINTS, START_Z = course()


def finish_station():
    return STATIONS[-1]


# ---------------------------------------------------------------- brushes
def _cross(u, v):
    return (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])


def _sub(a, b):
    return [a[i] - b[i] for i in range(3)]


def _planar(q):
    """Whether the quad's 4th point lies on the plane of the first three
    (within a unit: the .map's points are whole units)."""
    n = _cross(_sub(q[1], q[0]), _sub(q[2], q[0]))
    ln = math.sqrt(sum(k * k for k in n)) or 1
    return abs(sum(n[i] * (q[3][i] - q[0][i]) for i in range(3))) / ln < 0.1


def _slab(m, top, back, tex, out_tex):
    """A brush from a flat polygon (the surface: 3 or 4 points, in order)
    thickened THICK along back, a unit vector pointing out of the chute."""
    pts = [tuple(int(round(c)) for c in p) for p in top]
    if len(set(pts)) < len(pts):
        return
    n = _cross(_sub(pts[1], pts[0]), _sub(pts[2], pts[0]))
    if math.sqrt(sum(k * k for k in n)) < 1:
        return
    off = [int(round(back[i] * THICK)) for i in range(3)]
    k = len(pts)
    verts = pts + [(p[0] + off[0], p[1] + off[1], p[2] + off[2]) for p in pts]
    faces = [(0, 1, 2), (k, k + 1, k + 2)] + [(i, (i + 1) % k, k + i) for i in range(k)]
    m.world.append(m._brush(verts, faces, [tex, out_tex] + [out_tex] * k, True))


def _quad(m, q, back, tex, out_tex):
    """A facet between two stations: one slab, or two triangles when its
    four corners are not on a plane (a bank easing in, a drop on an arc)."""
    if _planar(q):
        _slab(m, q, back, tex, out_tex)
    else:
        _slab(m, [q[0], q[1], q[2]], back, tex, out_tex)
        _slab(m, [q[0], q[2], q[3]], back, tex, out_tex)


def _mid(a, b):
    return Station(0, (a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2, (a.yaw + b.yaw) / 2, (a.bank + b.bank) / 2)


def _outward(a, b, p0, p1):
    """The unit vector out of the chute behind the facet p0 -> p1 (profile
    points, in profile order: the channel is on the facet's right)."""
    du, dh = p1[0] - p0[0], p1[1] - p0[1]
    ln = math.hypot(du, dh)
    mid = _mid(a, b)
    o, w = mid.world(0, 0), mid.world(-dh / ln, du / ln)
    return _sub(w, o)


def _prism_on(m, pts3, depth_to, tex, top_off=0):
    """A prism under a polygon of world points (x, y, z): from z depth_to up
    to each point's own height plus top_off (the points must be planar)."""
    poly = [(p[0], p[1]) for p in pts3]
    if len(set((int(round(x)), int(round(y))) for x, y in poly)) < len(poly):
        return
    m.prism(poly, int(depth_to), [int(round(p[2] + top_off)) for p in pts3], tex)


def _pit(m, a, b, u0, u1, walls):
    """Lava under the floor between u0 and u1 (a hole, or the jump's gap):
    a solid bottom, the lava on it, and walls round it (walls: for each side
    (u0, u1, start, end) the height up to which its wall goes, in profile h)."""
    zl = int(min(a.z, b.z) - PIT)
    corners = [a.world(u0, 0), a.world(u1, 0), b.world(u1, 0), b.world(u0, 0)]
    poly = [(p[0], p[1]) for p in corners]
    m.prism(poly, zl - LAVA - 32, zl - LAVA, T_OUT)
    m.prism(poly, zl - LAVA, zl, T["lava"])
    sides = {"u0": (a, b, u0, -1), "u1": (a, b, u1, 1)}
    for name, top in walls.items():
        if name in sides:
            sa, sb, u, sgn = sides[name]
            uo = u + sgn * 16 * (1 if u1 > u0 else -1)
            pts = [sa.world(u, top), sb.world(u, top), sb.world(uo, top), sa.world(uo, top)]
        else:  # an end, across the way: the start station or the end one
            st = a if name == "start" else b
            dx, dy = math.cos(math.radians(st.yaw)), math.sin(math.radians(st.yaw))
            sgn = -1 if name == "start" else 1
            p0, p1 = st.world(u0, top), st.world(u1, top)
            pts = [p0, p1, (p1[0] + sgn * 16 * dx, p1[1] + sgn * 16 * dy, p1[2]),
                   (p0[0] + sgn * 16 * dx, p0[1] + sgn * 16 * dy, p0[2])]
        _prism_on(m, pts, zl - LAVA - 32, T_OUT, -1)


def _segment(m, seg):
    """One segment of the chute: a slab per facet of the section (none for
    the floor and corners over the gap, the floor beside a hole), a mound,
    a lava pit, and playerclip on the rims."""
    a, b = seg.a, seg.b
    pa, kinds = a.section(seg.tube)
    pb, _ = b.section(seg.tube)
    under = T_GRIP if seg.grip else T_ICE
    for i, kind in enumerate(kinds):
        if not seg.floor and kind in ("floor", "corner"):
            continue
        back = _outward(a, b, pa[i], pa[i + 1])
        tex = under if kind in ("floor", "corner") else T_ICE
        if kind == "floor" and seg.hole:
            # the floor either side of the hole
            h0, h1 = sorted(seg.hole[:2])
            for k0, k1 in ((F2, h1), (h0, -F2)):
                if abs(k0 - k1) > 1:
                    q = [a.world(k0, 0), a.world(k1, 0), b.world(k1, 0), b.world(k0, 0)]
                    _quad(m, q, back, tex, T_OUT)
            continue
        q = [a.world(*pa[i]), a.world(*pa[i + 1]), b.world(*pb[i + 1]), b.world(*pb[i])]
        _quad(m, q, back, tex, T_TUBE if kind == "roof" else T_OUT)
    if seg.hole:
        u0, u1 = seg.hole[:2]
        _pit(m, a, b, u0, u1, {"u0": -1, "u1": -1, "start": -1, "end": -1})
    if seg.bump:
        u0, u1, ha, hb = seg.bump
        top = [a.world(u0, ha), a.world(u1, ha), b.world(u1, hb), b.world(u0, hb)]
        if ha > 0 or hb > 0:
            _prism_on(m, top, int(min(a.z, b.z)) - 8, T_BUMP)
    if not seg.floor:
        _pit(m, a, b, HALF, -HALF, {"u0": CORNER, "u1": CORNER, "start": -1, "end": -1})
    if not seg.tube:
        for i, sgn in ((RIM_L, 1), (RIM_R, -1)):
            r0, r1 = a.world(*pa[i]), b.world(*pb[i])
            o0, o1 = a.world(pa[i][0] + sgn * 16, pa[i][1]), b.world(pb[i][0] + sgn * 16, pb[i][1])
            poly = [(r0[0], r0[1]), (r1[0], r1[1]), (o1[0], o1[1]), (o0[0], o0[1])]
            if len(set((int(round(x)), int(round(y))) for x, y in poly)) == 4:
                # its bottom follows the rim: a flat one at the lower end's height would stand
                # inside the chute under the higher end where the outer wall grows and leans in
                zb = [int(round(r0[2])), int(round(r1[2])), int(round(r1[2])), int(round(r0[2]))]
                m.prism(poly, zb, int(max(r0[2], r1[2]) + CLIP_H), T["clip"])


def _box_at(m, st, u0, u1, s0, s1, z0, z1, tex, top=None):
    """A box in a straight's frame (st: a station on it, s along the way
    from it, u to its left), as a prism."""
    dx, dy = math.cos(math.radians(st.yaw)), math.sin(math.radians(st.yaw))
    lx, ly = -dy, dx
    poly = [(st.x + s * dx + u * lx, st.y + s * dy + u * ly) for s, u in ((s0, u0), (s1, u0), (s1, u1), (s0, u1))]
    m.prism(poly, int(z0), int(z1), tex, top=top)


def _pad(m, x, y, z, target):
    """A teleporter pad like the park's, in the bobsleigh's colour."""
    m.box(x - 48, y - 48, z - 8, x + 48, y + 48, z + 4, PAD_TEX, detail=True)
    trig = []
    m.box(x - 48, y - 48, z + 4, x + 48, y + 48, z + 68, T["trigger"], entity=trig)
    m.entity("trigger_teleport", trig, target=target)


PAD_TEX = "oly/pad_bob"


def build(m):
    """The chute, the tower and its start box, the run-off, the supports,
    the tube's lights and the teleporters; returns the station."""
    chute = _into(m, lambda: [_segment(m, seg) for seg in SEGMENTS])
    st0, fin = STATIONS[0], STATIONS[-1]
    zt = int(round(st0.z))

    # the tower's top: a concrete deck (the start box) behind the line,
    # walled at the back and both sides, and four legs down to the ground
    deck = BOX + 16
    _box_at(m, st0, -HALF, HALF, -deck - 16, 0, zt - THICK, zt, T_OUT, top=T_GRIP)
    for u0, u1, s0, s1 in ((HALF, HALF + 16, -deck - 16, 0), (-HALF - 16, -HALF, -deck - 16, 0),
                           (-HALF - 16, HALF + 16, -deck - 16, -deck)):
        _box_at(m, st0, u0, u1, s0, s1, zt - THICK, zt + WALL_H, T_OUT, top=T_LIP)
        _box_at(m, st0, u0, u1, s0, s1, zt + WALL_H, zt + WALL_H + CLIP_H, T["clip"])
    for u in (HALF - 48, -HALF + 48):
        for s_ in (-deck, 0):
            _box_at(m, st0, u - 32, u + 32, s_ - 32, s_ + 32, ZGRASS, zt - THICK, T["tower"])
    m.entity("misc_teleporter_dest", targetname="bob_start",
             origin="%d %d %d" % (st0.x - 48 * math.cos(math.radians(st0.yaw)),
                                  st0.y - 48 * math.sin(math.radians(st0.yaw)), zt + 40),
             angle="%d" % st0.yaw)

    # the run-off: the U goes on flat, floor and corners of concrete, to a
    # wall across; two pads at its end, back up to the start and to the lobby
    zf = int(round(fin.z))
    dx, dy = math.cos(math.radians(fin.yaw)), math.sin(math.radians(fin.yaw))
    end = Station(fin.s + RUNOFF, fin.x + dx * RUNOFF, fin.y + dy * RUNOFF, fin.z, fin.yaw, 0)
    chute += _into(m, lambda: _segment(m, Segment(fin, end, grip=True)))
    # the chute is func_statics: out of vis, and with spawnflags 1 out of the
    # bots' AAS (mbspc's AAS_ValidEntity; the game ignores the flag): the bot
    # pilot follows the station's path instead, and thousands of sloped
    # brushes kept mbspc busy for over 20 minutes. A brush entity's hidden
    # faces are not culled, so its luxels are coarser (LIGHTMAP_SCALE):
    # light 49 s without the chute, 328 s with it at 16 units, 168 s at 32. Players collide with them as
    # with the world; a few hundred brushes each, in course order, so a trace
    # tests only the stretch it is near.
    for i in range(0, len(chute), ENTITY_BRUSHES):
        m.entity("func_static", chute[i:i + ENTITY_BRUSHES], spawnflags="1", _castShadows="1", _receiveShadows="1",
                 _lightmapscale=str(LIGHTMAP_SCALE))
    _box_at(m, end, -HALF - 16, HALF + 16, 0, 16, zf - THICK, zf + WALL_H, T_OUT, top=T_LIP)
    _box_at(m, end, -HALF - 16, HALF + 16, 0, 16, zf + WALL_H, zf + WALL_H + CLIP_H, T["clip"])
    for u, target in ((FLOOR / 4, "bob_start"), (-FLOOR / 4, "park_lobby")):
        px, py = end.x - dx * 96 - dy * u, end.y - dy * 96 + dx * u
        _pad(m, int(round(px)), int(round(py)), zf, target)

    # legs under the chute, about every 1024 units, where it is off the ground
    last = -1e9
    for seg in SEGMENTS:
        st = seg.a
        if st.s - last < 1024 or st.z < 160 or seg.hole or not seg.floor:
            continue
        last = st.s
        top = int(st.z - THICK * math.cos(math.radians(st.bank))) + 4
        m.box(int(st.x) - 24, int(st.y) - 24, ZGRASS, int(st.x) + 24, int(st.y) + 24, top, T["tower"], detail=True)

    # lights in the tube: down its middle, every other segment
    k = 0
    for seg in SEGMENTS:
        if seg.tube:
            if k % 2 == 0:
                p = tuple(int(round(c)) for c in seg.a.world(0, WALL_H))
                m.entity("light", origin="%d %d %d" % p, light="2500")
            k += 1

    return {"bobsleigh": station()}


def _into(m, make):
    """The brushes make() adds to the world, taken out of it."""
    n = len(m.world)
    make()
    out = m.world[n:]
    del m.world[n:]
    return out


def _free_middle(blocked, prev=0.0):
    """The middle of the widest stretch of floor (FLOOR/2 - 48 either side)
    clear of the blocked spans ((u0, u1) or (u0, u1, side): side picks the
    stretch on that side of the centre line); None if nothing is clear.
    Between stretches about as wide, the one nearest prev."""
    edges = [(-F2 + 48, F2 - 48)]
    pref = 0
    for obj in blocked:
        b0, b1 = sorted(obj[:2])
        pref = obj[2] if len(obj) > 2 else pref
        out = []
        for e0, e1 in edges:
            if b1 <= e0 or b0 >= e1:
                out.append((e0, e1))
                continue
            if b0 - 24 > e0:
                out.append((e0, b0 - 24))
            if b1 + 24 < e1:
                out.append((b1 + 24, e1))
        edges = out
    if pref:
        edges = [e for e in edges if (e[0] + e[1]) * pref > 0] or edges
    if not edges:
        return None
    widest = max(e[1] - e[0] for e in edges)
    e0, e1 = min((e for e in edges if e[1] - e[0] > widest - 32), key=lambda e: abs((e[0] + e[1]) / 2 - prev))
    return (e0 + e1) / 2


def _path():
    """The bot's line (the station's "path"): the centre line, moved aside
    for each hole and mound from HOLE_LEAD before it to HOLE_TAIL past it (onto
    the middle of the widest floor left); a point every PATH_STEP units at
    most, and at every hole and mound's ends."""
    spans = []
    for seg in SEGMENTS:
        for obj in (seg.hole, seg.bump[:2] if seg.bump else None):
            if obj:
                spans.append((seg.a.s - HOLE_LEAD, seg.b.s + HOLE_TAIL, obj))
    keys = {round(s0 + HOLE_LEAD) for s0, _, _ in spans} | {round(s1 - HOLE_TAIL) for _, s1, _ in spans}
    out, last, u = [], -1e9, 0.0
    for k, st in enumerate(STATIONS):
        if st.s - last < PATH_STEP and k != len(STATIONS) - 1 and round(st.s) not in keys:
            continue
        last = st.s
        # clear of every obstacle whose lead has begun if one line can be, else of the earliest
        near = sorted((s0, obj) for s0, s1, obj in spans if s0 <= st.s <= s1)
        if near:
            m = _free_middle([obj for _, obj in near], u)
            u = m if m is not None else _free_middle([obj for s0, obj in near if obj == near[0][1]], u)
        else:
            u = 0
        p = st.world(u, 0)
        out.append([int(round(p[0])), int(round(p[1])), int(round(p[2])) + EYE])
    assert len(out) <= 128, len(out)
    return out


HOLE_LEAD = 1536
HOLE_TAIL = 192
GATE_SLACK = 128              # gates reach this far past the walls: a rider high on a banked wall is wider
PATH_STEP = 192


def station():
    st0, fin = STATIONS[0], STATIONS[-1]
    gates = []
    for st in CHECKPOINTS:   # each across the chute, its centre on the floor's centre line
        x, y, z = st.world(0, 0)
        gates.append(gate(int(round(x)), int(round(y)), int(round(st.yaw)) % 360, HALF + GATE_SLACK, z=int(round(z)),
                          height=WALL_H + OUTER_EXTRA))
    return {"start": pt(int(round(st0.x)), int(round(st0.y)), int(round(st0.z)), yaw=int(st0.yaw) % 360),
            "mark": pt(int(round(fin.x)), int(round(fin.y)), int(round(fin.z)), yaw=int(round(fin.yaw)) % 360),
            "width": HALF - 16, "back": TRACK_BACK, "gates": gates, "path": _path()}


def length():
    return STATIONS[-1].s


# ---------------------------------------------------------------- the plan
def plan(rect, text):
    """The chute on the park's plan: a box per stretch (the plan draws rectangles)."""
    for seg in SEGMENTS[::2]:
        xs = [seg.a.world(u, 0)[0] for u in (HALF, -HALF)] + [seg.b.world(u, 0)[0] for u in (HALF, -HALF)]
        ys = [seg.a.world(u, 0)[1] for u in (HALF, -HALF)] + [seg.b.world(u, 0)[1] for u in (HALF, -HALF)]
        rect((min(xs), min(ys), max(xs), max(ys)), "#9fd0e0")
    text((PX0 + PX1) / 2, PY1 - 300, "Bobsleigh (O-57)")
