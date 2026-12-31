"""O-58: the BFG tube, a long sealed tube that coils through the air over
the park's second row (plot k=4, park.py's "bfgtube"), raced start to
finish with the BFG (bfgtube in g_oly_ev_weapon.c).

The tube follows a 3D centre line made of straight runs and arcs (an arc
that climbs is a helix), sampled into straight segments that bend at most
ARC_STEP degrees each:

    - the start chute at the south end, 3 m up, heading north (narrow, flat
      floored: the start box and line are in it)
    - S-bends north over the plot, wide and narrow, dipping and rising
    - a helix at the north end: two turns anticlockwise, climbing 70 m
    - the way back south high over the bends, falling in wide curves
    - the finish chute heading south, narrow and flat floored, the finish
      line in it and a teleporter to the lobby filling its end

Its cross-section is a regular decagon (SIDES), from 12 to 24 m across
(radius R_MIN to R_MAX at the corners), tapering from one width to the
next along the runs. Each segment is a straight frustum and each side of
it one brush: the inner face, the outer face SHELL further out, the seams
with its neighbours (the planes through the axis and the corners, shared,
so the sides meet exactly) and the ends (the mitre planes halfway between
two segments' directions). Each segment's frame is the last one mirrored
in their mitre plane, so the decagons meet exactly at every joint (a
discrete rotation minimising frame); a slight twist spread along the tube
(< 0.1 degree a joint) brings a flat side to the bottom at both chutes. All
of it is one func_static (see build()): it hides nothing from vis, and
bspc leaves it out of the bots' areas.

The checkpoints (gates) stand every GATE_STEP along the centre line, each
across the whole tube: half its width wide, and from far below to far above
its centre, so nobody in the tube passes wide of one; the coils of the
helix are PITCH apart, out of each other's gates. validate() walks the
centre line (and lines near the walls) through the game's gate rules and
checks the tube never comes near itself.
"""
import math

from .kit import *
from . import park

SIDES = 10
SHELL = 32
R_MIN, R_MAX = 192, 384       # the decagon's corner radius: 12 to 24 m across
R_CHUTE = 224                 # the start chute
R_FINISH = 160                # the finish chute: a player anywhere in it is within the finish line's height
ARC_STEP = 10.0               # degrees an arc turns per segment
LINE_STEP = 512               # longest straight segment
GATE_STEP = 576               # a gate every 18 m along the centre line
LIGHT_STEP = 448
LIGHT = 1400
COLOR = "0.7 1 0.6"           # the BFG's green
CLEAR = 96                    # the tube's outsides never come closer than this to each other
APOTHEM = math.cos(math.pi / SIDES)

PLOT = park.PLOTS["bfgtube"]
X0, Y0, X1, Y1 = PLOT
CX = (X0 + X1) // 2

START_BACK = 160              # the start line this far from the tube's closed south end
FLOOR0 = ZG + 96              # the start chute's floor, 3 m over the ground
START = (CX - 900, Y0 + 458)  # the tube's south end (centre line, x and y)
FINISH_RUNOFF = 512           # past the finish line: the teleporter fills the last TELE of it
TELE = 128
PITCH = 1150                  # the helix climbs this much a turn
HELIX_R = 940
S_R, S_R2 = 940, 920          # the S-bends' radii, north and back south

TEX_IN = "base_wall/bluemetal2"
TEX_RING = "base_trim/metal_01_ribbed_trim_blue"   # every RING_EVERY-th segment: shows the speed
RING_EVERY = 3
TEX_OUT = "base_wall/concrete_dark"
TEX_END = "oly/pad_lime"


def pieces():
    """The centre line: ("line", length, rise, radius at its end) and
    ("arc", radius, degrees left (+) or right (-), rise, radius at its end).
    The radius changes linearly along a piece."""
    return [
        ("line", 576, 0, R_CHUTE),                 # the start chute
        ("line", 384, 192, 352),
        ("arc", S_R, -60, 192, R_MAX),             # an S-bend north: right, left, right, dipping and rising
        ("arc", S_R, 120, -160, 256),
        ("arc", S_R, -60, 224, R_MIN),
        ("arc", 900, -90, 96, 320),                # round to the helix's south point, heading east
        # the helix: two turns anticlockwise, wide, narrow, wide
        ("arc", HELIX_R, 180, PITCH // 2, R_MAX),
        ("arc", HELIX_R, 180, PITCH // 2, 256),
        ("arc", HELIX_R, 180, PITCH // 2, R_MIN),
        ("arc", HELIX_R, 180, PITCH // 2, 320),
        # out at its top round to the south, and back down the east side, falling through an S-bend
        ("arc", 900, -90, -64, R_MAX),
        ("arc", S_R2, -60, -400, 288),
        ("arc", S_R2, 120, -480, R_MIN),
        ("arc", S_R2, -60, -400, 256),
        ("line", 512, 0, R_FINISH),                # the finish chute: the line, then the run-off
        ("line", FINISH_RUNOFF, 0, R_FINISH),
    ]


# ---------------------------------------------------------------- vectors
def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def mul(a, k):
    return (a[0] * k, a[1] * k, a[2] * k)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(a):
    n = math.sqrt(dot(a, a))
    return (a[0] / n, a[1] / n, a[2] / n)


def rotate(v, axis, ang):
    """v turned ang radians round the unit axis (Rodrigues)."""
    c, s = math.cos(ang), math.sin(ang)
    return add(add(mul(v, c), mul(cross(axis, v), s)), mul(axis, dot(axis, v) * (1 - c)))


# ---------------------------------------------------------------- the centre line
def nodes():
    """The centre line's nodes: [(point, radius)], the first at the tube's
    south end, the last at its north... finish end."""
    x, y = START
    p = (float(x), float(y), FLOOR0 + R_CHUTE * APOTHEM)
    h = 90.0
    r = float(R_CHUTE)
    out = [(p, r)]
    for pc in pieces():
        if pc[0] == "line":
            _, length, rise, r1 = pc
            n = max(1, int(math.ceil(length / LINE_STEP)))
            d = (math.cos(math.radians(h)), math.sin(math.radians(h)))
            for i in range(1, n + 1):
                t = i / n
                out.append(((p[0] + d[0] * length * t, p[1] + d[1] * length * t, p[2] + rise * t), r + (r1 - r) * t))
        else:
            _, rad, deg, rise, r1 = pc
            n = max(1, int(math.ceil(abs(deg) / ARC_STEP)))
            side = 1 if deg > 0 else -1
            ca = math.radians(h + 90 * side)            # the arc's centre, left or right of the heading
            c = (p[0] + rad * math.cos(ca), p[1] + rad * math.sin(ca))
            a0 = math.radians(h - 90 * side)            # the start point seen from the centre
            for i in range(1, n + 1):
                t = i / n
                a = a0 + math.radians(deg) * t
                out.append(((c[0] + rad * math.cos(a), c[1] + rad * math.sin(a), p[2] + rise * t), r + (r1 - r) * t))
            h += deg
        p, r = out[-1]
    return out


NODES = nodes()


def frames():
    """Per segment: (start point, end point, direction, u, v, r0, r1, start
    mitre normal, end mitre normal). u, v span the cross-section; a corner
    of the decagon is at angle 36 k from u, so with u level and v up its
    bottom side is flat. Each frame is the one before mirrored in their
    mitre plane, then a twist spread along the tube turns the last one
    level too."""
    segs = []
    d0 = unit(sub(NODES[1][0], NODES[0][0]))
    v = (0.0, 0.0, 1.0)
    v = unit(sub(v, mul(d0, dot(v, d0))))
    u = cross(d0, v)  # u points to the right of the way: u x v = -d
    prev = None
    for k in range(len(NODES) - 1):
        a, b = NODES[k][0], NODES[k + 1][0]
        d = unit(sub(b, a))
        if prev:
            n = unit(add(prev, d))  # the mitre plane's normal
            # mirrored: prev goes to -d, and u x v = -prev to u' x v' = -d (a mirror turns the cross product)
            u = sub(u, mul(n, 2 * dot(u, n)))
            v = sub(v, mul(n, 2 * dot(v, n)))
        segs.append([a, b, d, u, v, NODES[k][1], NODES[k + 1][1]])
        prev = d
    # the twist: the last segment's bottom side flat (its v nearest up, modulo a side)
    dl = segs[-1][2]
    up = unit(sub((0.0, 0.0, 1.0), mul(dl, dot((0.0, 0.0, 1.0), dl))))
    ul, vl = segs[-1][3], segs[-1][4]
    ang = math.atan2(dot(up, ul), dot(up, vl))  # turning v by ang round d (towards d x v = u) brings it to up
    step = 2 * math.pi / SIDES
    ang = (ang + step / 2) % step - step / 2
    for k, s in enumerate(segs):
        t = ang * k / (len(segs) - 1)
        s[3] = rotate(s[3], s[2], t)
        s[4] = rotate(s[4], s[2], t)
    out = []
    for k, s in enumerate(segs):
        m0 = s[2] if k == 0 else unit(add(segs[k - 1][2], s[2]))
        m1 = s[2] if k == len(segs) - 1 else unit(add(s[2], segs[k + 1][2]))
        out.append(tuple(s) + (m0, m1))
    return out


FRAMES = frames()


def corner(f, j, radius_of, plane_pt, plane_n):
    """Corner j's edge line of segment f (at radius_of(r) from the axis)
    where it meets the plane through plane_pt with normal plane_n."""
    a, b, d, u, v, r0, r1 = f[:7]
    length = math.sqrt(dot(sub(b, a), sub(b, a)))
    th = 2 * math.pi * j / SIDES
    e = add(mul(u, math.cos(th)), mul(v, math.sin(th)))
    q0, q1 = radius_of(r0), radius_of(r1)
    k = (q1 - q0) / length
    # a + t d + (q0 + k t) e on the plane
    t = -(dot(plane_n, sub(a, plane_pt)) + q0 * dot(plane_n, e)) / (dot(plane_n, d) + k * dot(plane_n, e))
    return add(add(a, mul(d, t)), mul(e, q0 + k * t))


def _frustum_rings(f):
    """A segment's own corners, as a straight frustum: (inner at its start,
    inner at its end, outer at its start, outer at its end), SIDES each."""
    a, b = f[0], f[1]
    m0, m1 = f[7], f[8]

    def inner(r):
        return r

    def outer(r):
        return r + SHELL / APOTHEM

    return ([corner(f, j, inner, a, m0) for j in range(SIDES)], [corner(f, j, inner, b, m1) for j in range(SIDES)],
            [corner(f, j, outer, a, m0) for j in range(SIDES)], [corner(f, j, outer, b, m1) for j in range(SIDES)])


def _shared_rings():
    """Each joint's corners, shared by the segments on both sides. Mirrored
    frames put both segments' corner j at the same point of the mitre plane
    when the radius does not change; where it does, their frustums cut the
    plane a few units apart and the joint takes the middle. So the seams and
    the ends of neighbouring brushes are the same planes: no cracks."""
    own = [_frustum_rings(f) for f in FRAMES]
    out = []
    for k in range(len(FRAMES)):
        i0, i1, o0, o1 = own[k]
        if k > 0:
            i0 = [mul(add(p, q), 0.5) for p, q in zip(own[k - 1][1], i0)]
            o0 = [mul(add(p, q), 0.5) for p, q in zip(own[k - 1][3], o0)]
        if k < len(FRAMES) - 1:
            i1 = [mul(add(p, q), 0.5) for p, q in zip(i1, own[k + 1][0])]
            o1 = [mul(add(p, q), 0.5) for p, q in zip(o1, own[k + 1][2])]
        out.append((i0, i1, o0, o1))
    return out


RINGS = _shared_rings()


def rings(f):
    return RINGS[FRAMES.index(f)]


def ipt(p):
    return (int(round(p[0])), int(round(p[1])), int(round(p[2])))


def _solid(m, out, verts, faces, tex):
    out.append(m._brush([ipt(p) for p in verts], faces, tex, True))


def build(m):
    """The tube, its end caps, its lamps, the teleporters; returns the station.

    The tube's brushes are one func_static with spawnflags 1, not world
    brushes: bspc builds the bots' areas from the world and a few entity
    kinds, func_static among them unless spawnflags has 1 (the game reads
    no spawnflags for it), and 1400 slanted brushes made it take many
    minutes instead of one; the bot here flies by its pilot, not the areas. The game collides with it like a
    wall. q3map2 lights it and, with _castShadows, lets it cast shadows (an
    entity casts none by default: the lamps inside would light the park)."""
    tube = []
    for k, f in enumerate(FRAMES):
        i0, i1, o0, o1 = rings(f)
        tin = TEX_RING if k % RING_EVERY == RING_EVERY - 1 else TEX_IN
        for j in range(SIDES):
            jn = (j + 1) % SIDES
            verts = [i0[j], i0[jn], i1[j], i1[jn], o0[j], o0[jn], o1[j], o1[jn]]
            # inner, outer, seam j, seam j+1, start, end
            faces = [(0, 1, 2), (4, 5, 6), (0, 2, 4), (1, 3, 5), (0, 1, 4), (2, 3, 6)]
            # the ends always lie against a neighbour or a cap (the joints' corners are shared): caulk. The
            # seams may show a sliver where neighbouring inner faces are not quite coplanar: the wall's
            _solid(m, tube, verts, faces, [tin, TEX_OUT, tin, tin, T["caulk"], T["caulk"]])
    # the end caps: the outer decagon, SHELL thick, across each end
    for f, end in ((FRAMES[0], 0), (FRAMES[-1], 1)):
        i0, i1, o0, o1 = rings(f)
        ring = o0 if end == 0 else o1
        out = mul(f[2], -SHELL if end == 0 else SHELL)
        verts = ring + [add(p, out) for p in ring]
        n = SIDES
        faces = [(0, 1, 2), (n, n + 1, n + 2)] + [(j, (j + 1) % n, n + j) for j in range(n)]
        _solid(m, tube, verts, faces, [TEX_END if end else TEX_OUT, TEX_OUT] + [TEX_OUT] * n)
    m.entity("func_static", tube, spawnflags="1", _castShadows="1", _lightmapscale="2")

    for p in light_points():
        m.entity("light", origin="%d %d %d" % ipt(p), light=str(LIGHT), _color=COLOR)

    st = station()
    s = st["start"]
    yaw = s["yaw"]
    dx, dy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    m.entity("misc_teleporter_dest", targetname="bfgtube_start",
             origin="%d %d %d" % (s["x"] - 48 * dx, s["y"] - 48 * dy, s["z"] - EYE + 40), angle=str(yaw))
    # the pad into it, beside the plot's arrival point (park.py puts the one back to the lobby east of it)
    ax, ay = park.arrival("bfgtube")
    park._pad(m, ax - 320, ay - 128, park.PAD_TEX["bfgtube"], "bfgtube_start")
    # the teleporter back to the lobby: the last TELE of the finish chute, wall to wall
    a, b, d = FRAMES[-1][0], FRAMES[-1][1], FRAMES[-1][2]
    r = FRAMES[-1][6]
    assert abs(d[2]) < 1e-6 and (abs(d[0]) < 1e-6 or abs(d[1]) < 1e-6), d  # axis aligned
    e = sub(b, mul(d, TELE))
    lo = [min(b[i], e[i]) - (r if abs(d[i]) < 0.5 else 0) for i in range(3)]
    hi = [max(b[i], e[i]) + (r if abs(d[i]) < 0.5 else 0) for i in range(3)]
    trig = []
    m.box(int(lo[0]), int(lo[1]), int(lo[2]), int(hi[0]), int(hi[1]), int(hi[2]), T["trigger"], entity=trig)
    m.entity("trigger_teleport", trig, target="park_lobby")
    return {"bfgtube": st}


def _arclen():
    """Cumulative length along the centre line at each node."""
    s = [0.0]
    for k in range(len(NODES) - 1):
        s.append(s[-1] + math.sqrt(dot(sub(NODES[k + 1][0], NODES[k][0]), sub(NODES[k + 1][0], NODES[k][0]))))
    return s


ARC = _arclen()


def at_length(L):
    """(point, direction, radius) on the centre line L from its south end."""
    for k in range(len(NODES) - 1):
        if ARC[k + 1] >= L or k == len(NODES) - 2:
            t = (L - ARC[k]) / (ARC[k + 1] - ARC[k])
            a, b = NODES[k][0], NODES[k + 1][0]
            p = add(a, mul(sub(b, a), t))
            return p, unit(sub(b, a)), NODES[k][1] + (NODES[k + 1][1] - NODES[k][1]) * t
    raise ValueError(L)


def length():
    """From the start line to the finish line, along the centre line (units)."""
    return ARC[-1] - FINISH_RUNOFF - START_BACK


def light_points():
    n = int(ARC[-1] // LIGHT_STEP)
    return [at_length((i + 0.5) * ARC[-1] / n)[0] for i in range(n)]


def _yaw(d):
    return int(round(math.degrees(math.atan2(d[1], d[0])))) % 360


def station():
    p, d, r = at_length(START_BACK)
    q, e, rf = at_length(ARC[-1] - FINISH_RUNOFF)
    floor0 = p[2] - r * APOTHEM
    gates = []
    n = int((ARC[-1] - FINISH_RUNOFF - START_BACK) // GATE_STEP)
    for i in range(1, n + 1):
        L = START_BACK + (ARC[-1] - FINISH_RUNOFF - START_BACK) * i / (n + 1)
        g, gd, gr = at_length(L)
        # origin at the centre: gate() adds EYE to its z, so take it off
        gates.append({"x": int(round(g[0])), "y": int(round(g[1])), "z": int(round(g[2])), "yaw": _yaw(gd),
                      "width": int(gr) + 64, "height": int(gr) + 160})
    # spawn points in the start box, on the chute's flat floor (the game's own spread, a quarter of the
    # station's width a player, would put the outer ones inside the chute's sloping sides)
    spawns = [{"x": int(round(p[0] - d[0] * back + d[1] * side)), "y": int(round(p[1] - d[1] * back - d[0] * side)),
               "z": int(round(floor0)) + EYE, "yaw": _yaw(d)} for back in (40, 80) for side in (0, -40, 40)]
    assert all(abs(sp["x"] - p[0]) + abs(sp["y"] - p[1]) < TRACK_BACK + 40 for sp in spawns)
    assert 40 + 16 < r * math.sin(math.pi / SIDES), "the spawns' boxes stand on the flat floor"
    return {"spawns": spawns,
            "start": {"x": int(round(p[0])), "y": int(round(p[1])), "z": int(round(floor0)) + EYE, "yaw": _yaw(d)},
            # the finish line's height band (128 round its point) covers the whole narrow chute
            "mark": {"x": int(round(q[0])), "y": int(round(q[1])), "z": int(round(q[2] - 4)), "yaw": _yaw(e)},
            "width": int(r) - 16, "back": TRACK_BACK, "gates": gates}


# ---------------------------------------------------------------- checks
def _seg_dist(p1, q1, p2, q2):
    """Closest distance between two 3D segments (sampled: good to a few units here)."""
    best = 1e18
    for i in range(9):
        a = add(p1, mul(sub(q1, p1), i / 8))
        # closest point on segment 2 to a
        d = sub(q2, p2)
        t = max(0.0, min(1.0, dot(sub(a, p2), d) / dot(d, d)))
        c = add(p2, mul(d, t))
        best = min(best, math.sqrt(dot(sub(a, c), sub(a, c))))
    return best


def _gate_cross(g, a, b):
    """kit-side copy of OLY_GateCross (g_olympics_marks.h): 0 none, 1 passed, 2 wide."""
    yaw = math.radians(g["yaw"])
    dx, dy = math.cos(yaw), math.sin(yaw)
    d0 = (a[0] - g["x"]) * dx + (a[1] - g["y"]) * dy
    d1 = (b[0] - g["x"]) * dx + (b[1] - g["y"]) * dy
    if not (d0 < 0 <= d1):
        return 0
    t = d0 / (d0 - d1)
    px, py, pz = (a[i] + (b[i] - a[i]) * t for i in range(3))
    side = abs((py - g["y"]) * dx - (px - g["x"]) * dy)
    if side <= g["width"] and g["z"] - g["height"] <= pz <= g["z"] + g["height"]:
        return 1
    return 2 if side <= g["width"] * 4 else 0


def _line_cross(pt, width, a, b):
    """OLY_CrossLine: 0 none, 1 hit, 2 miss (OLY_LINE_HEIGHT 128)."""
    yaw = math.radians(pt["yaw"])
    dx, dy = math.cos(yaw), math.sin(yaw)
    d0 = (a[0] - pt["x"]) * dx + (a[1] - pt["y"]) * dy
    d1 = (b[0] - pt["x"]) * dx + (b[1] - pt["y"]) * dy
    if not (d0 < 0 <= d1):
        return 0
    t = d0 / (d0 - d1)
    px, py, pz = (a[i] + (b[i] - a[i]) * t for i in range(3))
    side = (py - pt["y"]) * dx - (px - pt["x"]) * dy
    return 1 if abs(side) <= width and abs(pz - pt["z"]) <= 128 else 2


def validate():
    """The tube stays in its plot and under the sky, never comes near
    itself, and a run anywhere in it passes every gate in order and the
    finish only at its end. Returns a summary line."""
    st = station()
    assert len(st["gates"]) <= 64, "more gates than the game loads (OLYS_MAX_GATES)"
    lo_z = min(p[2] - r for p, r in NODES)
    hi_z = max(p[2] + r for p, r in NODES)
    for p, r in NODES:
        ro = r + SHELL / APOTHEM + 8
        assert X0 + ro <= p[0] <= X1 - ro and Y0 + ro <= p[1] <= Y1 - ro, ("out of the plot", p, r)
    assert lo_z - SHELL > ZG + 32 and hi_z + SHELL < ZSKY - 128, (lo_z, hi_z)
    # clearance between segments far apart along the tube
    segs = [(NODES[k][0], NODES[k + 1][0], max(NODES[k][1], NODES[k + 1][1])) for k in range(len(NODES) - 1)]
    worst = 1e9
    for i in range(len(segs)):
        for j in range(i + 1, len(segs)):
            if ARC[j] - ARC[i + 1] < 3 * R_MAX:
                continue
            need = (segs[i][2] + segs[j][2]) / APOTHEM + 2 * SHELL / APOTHEM + CLEAR
            d = _seg_dist(*segs[i][:2], *segs[j][:2])
            worst = min(worst, d - need)
            assert d >= need, ("the tube comes near itself", i, j, d, need)
    # runs: the centre line and lines near the walls, finely stepped
    total = ARC[-1]
    for off_u, off_v in ((0, 0), (0.8, 0), (-0.8, 0), (0, 0.75), (0, -0.75), (0.55, 0.55), (-0.55, -0.55)):
        nxt, prev, finished = 0, None, False
        L = START_BACK + 1
        while L < total - TELE:
            p, d, r = at_length(L)
            k = max(i for i in range(len(NODES) - 1) if ARC[i] <= L) if L > 0 else 0
            u, v = FRAMES[k][3], FRAMES[k][4]
            q = add(p, add(mul(u, off_u * r * APOTHEM - 0), mul(v, off_v * r * APOTHEM)))
            if prev:
                while nxt < len(st["gates"]):
                    c = _gate_cross(st["gates"][nxt], prev, q)
                    later = [i for i in range(nxt + 1, len(st["gates"])) if _gate_cross(st["gates"][i], prev, q) == 1]
                    assert not later, ("a later gate first", off_u, off_v, nxt, later, L)
                    assert c != 2, ("wide of gate", nxt, off_u, off_v, L)
                    if c == 1:
                        nxt += 1
                        continue
                    break
                lc = _line_cross(st["mark"], st["width"], prev, q)
                if lc == 1:
                    assert nxt == len(st["gates"]) and not finished, ("finish crossed early", nxt, L)
                    finished = True
            prev = q
            L += 8
        assert nxt == len(st["gates"]) and finished, ("run did not finish", off_u, off_v, nxt, finished)
    return "bfgtube: %d segments, %d brushes, %d gates, %d lights, %.0f m start to finish, z %d..%d, clearance +%d" % (
        len(FRAMES), len(FRAMES) * SIDES + 2, len(st["gates"]), len(light_points()), length() / 32, lo_z, hi_z, worst)


def plan(rect, text):
    """The tube on the plan: its centre line as small squares, and a label."""
    for p, r in NODES[::2]:
        rect((p[0] - r, p[1] - r, p[0] + r, p[1] + r), "#9a7fd0")
    text(CX, Y0 + 300, "Tubo BFG (O-58)")


if __name__ == "__main__":
    print(validate())
