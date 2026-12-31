"""Map kit for the Olympics stadium: textures, heights, the .map writer and
small geometry helpers shared by every venue module."""
import math

# ---------------------------------------------------------------- textures
T = {
    "caulk": "common/caulk",
    "sky": "oly/sky",
    "grass": "ct_ct3ctf2/grass",
    "plaza": "base_floor/concrete",
    "lobby": "base_floor/clang_floor",
    "track": "oly/track",
    "line": "oly/line",              # R-06: painted white (shaders.py), common/white until then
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
    "ice": "oly/ice",                # O-60: the icefall rings; was base_wall/chrome_env, an environment map image drawn flat
    "slick": "common/slick",
    "trigger": "common/trigger",
    "jumppad": "sfx/bouncepad01_block17",
    "hurdle": "base_trim/cautionstripes_01",
    "rail": "base_trim/border11",
    "tower": "base_support/support1shiny",
    "clip": "common/clip",
    "lamp": "base_light/ceil1_38",
    "ice_slick": "oly/ice",          # O-28: the rink's visible ice, surfaceparm slick (shaders.py)
    "slide": "oly/slick",            # O-44: the slide lap's floor, surfaceparm slick (shaders.py)
    "slide_lane": "oly/slick_lane",  # O-44: its yellow lane lines, the white edge and start and finish lines,
    "slide_edge": "oly/slick_line",  # and the chevron rows pointing the way round (east, west): all slick too
    "slide_chev_e": "oly/slick_chevron_e",
    "slide_chev_w": "oly/slick_chevron_w",
    "slide_lane_mark": "oly/slick_lane_mark",   # the same lines lying on the banked bends: nonsolid strips
    "slide_edge_mark": "oly/slick_line_mark",
    "tunnel_floor": "base_floor/diamond2c",        # O-45: the weapon tunnel under the slide lap (tunnel.py)
    "tunnel_top": "base_floor/clang_floor",        # its raised sections' tops,
    "tunnel_step": "base_trim/cautionstripes_01",  # their faces,
    "tunnel_wall": "base_wall/metal_lighttone",   # O-60: plain, tiles; concrete_darktrim_blue's rusty band repeated every 4 m
    "tunnel_ceiling": "base_wall/concrete_dark",
    "tunnel_lamp": "oly/tunnel_lamp",              # and the lamps' panels: fullbright, no light of their own
    "tr_target": "oly/tr_target",                  # O-54: the trampoline target's rings, one image (jumps.py)
}

# ---------------------------------------------------------------- layout
ZB = -704                 # basement floor
ZG = 0                    # top of tracks and paved areas; grass is 8 lower
ZGRASS = ZG - 8
ZSKY = 16384             # O-56: 512 m, over the highest rocket stack off the ramp (stack.py)
DETAIL = 0x8000000         # content flag: detail brushes do not split the BSP
EYE = 24                  # a standing player's origin is 24 units above the floor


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
            # t: a shader name (world aligned, 0.5 units a texel), or
            # (name, shift s, shift t, scale s, scale t) from fitted()
            t, tc = (t, "0 0 0 0.5 0.5") if isinstance(t, str) else (t[0], "%.4f %.4f 0 %.6f %.6f" % t[1:])
            lines.append("( %d %d %d ) ( %d %d %d ) ( %d %d %d ) %s %s %d 0 0"
                         % (a[0], a[1], a[2], b[0], b[1], b[2], c[0], c[1], c[2], t, tc, DETAIL if detail else 0))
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

    def slab(self, poly, cuts, plane, lift, tex, detail=True):
        """A thin brush lying on a sloped plane (O-46): convex polygon (x, y)
        cut by the vertical lines in cuts (each ((x, y), (x, y), keep), keep a
        point on the side to keep), from the plane up to the plane lifted by
        lift. plane is three integer points (x, y, z) of the surface it lies
        on, so its faces are exactly that plane and that plane lifted: none of
        it ends up under the surface, as a strip with rounded corner heights
        would where the surface is two triangles."""
        pts = [(int(round(x)), int(round(y))) for x, y in poly]
        cx = sum(p[0] for p in pts) / len(pts)
        cy = sum(p[1] for p in pts) / len(pts)
        sides = [(pts[i], pts[(i + 1) % len(pts)], (cx, cy)) for i in range(len(pts))]
        sides += [((int(round(a[0])), int(round(a[1]))), (int(round(b[0])), int(round(b[1]))), k) for a, b, k in cuts]
        (p0, p1, p2) = plane
        u = [p1[i] - p0[i] for i in range(3)]
        v = [p2[i] - p0[i] for i in range(3)]
        n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        if n[2] < 0:
            n = (-n[0], -n[1], -n[2])

        def zat(x, y):
            return p0[2] - (n[0] * (x - p0[0]) + n[1] * (y - p0[1])) / n[2]

        # a point inside: the centre of the polygon left by the cuts, halfway up
        def side(a, b, p):
            return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])

        left = [(float(x), float(y)) for x, y in pts]
        for a, b, k in sides[len(pts):]:
            s = 1 if side(a, b, k) > 0 else -1
            out = []
            for i, p in enumerate(left):
                q = left[(i + 1) % len(left)]
                dp, dq = s * side(a, b, p), s * side(a, b, q)
                if dp >= 0:
                    out.append(p)
                if (dp >= 0) != (dq >= 0):
                    t = dp / (dp - dq)
                    out.append((p[0] + t * (q[0] - p[0]), p[1] + t * (q[1] - p[1])))
            left = out
        assert len(left) >= 3, (poly, cuts)
        ix, iy = sum(p[0] for p in left) / len(left), sum(p[1] for p in left) / len(left)
        inside = (ix, iy, zat(ix, iy) + lift / 2)

        def face(a, b, c, t):
            # q3map2: normal = (c - a) x (b - a), pointing out of the brush
            uu = [c[i] - a[i] for i in range(3)]
            vv = [b[i] - a[i] for i in range(3)]
            nn = [uu[1] * vv[2] - uu[2] * vv[1], uu[2] * vv[0] - uu[0] * vv[2], uu[0] * vv[1] - uu[1] * vv[0]]
            if sum(nn[i] * (inside[i] - a[i]) for i in range(3)) > 0:
                b, c = c, b
            return "( %d %d %d ) ( %d %d %d ) ( %d %d %d ) %s 0 0 0 0.5 0.5 %d 0 0" % (
                a + b + c + (t, DETAIL if detail else 0))

        lines = ["{"]
        for (ax, ay), (bx, by), _ in sides:
            lines.append(face((ax, ay, 0), (bx, by, 0), (ax, ay, 64), tex))
        lines.append(face(*plane, t=tex))
        lines.append(face(*[(x, y, z + lift) for x, y, z in plane], t=tex))
        lines.append("}")
        self.world.append("\n".join(lines))

    def pyramid(self, poly, zb, apex, tex):
        n = len(poly)
        v = [(int(round(x)), int(round(y)), zb) for x, y in poly] + [apex]
        faces = [(0, 1, 2)] + [(i, (i + 1) % n, n) for i in range(n)]
        self.world.append(self._brush(v, faces, [tex] * (n + 1), True))

    def ramp(self, x0, x1, ylow, yhigh, zlow, zhigh, tex, detail=False):
        """Wedge rising from (ylow, zlow) to (yhigh, zhigh), full height at yhigh."""
        v = [(x0, ylow, zlow), (x1, ylow, zlow), (x1, yhigh, zlow), (x0, yhigh, zlow),
             (x0, yhigh, zhigh), (x1, yhigh, zhigh)]
        faces = [(0, 1, 2), (0, 1, 5), (2, 3, 4), (0, 3, 4), (1, 2, 5)]
        self.world.append(self._brush(v, faces, [tex] * 5, detail))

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


# O-54: the size q3map2 takes our images to be. It reads the shaders from the
# build's fs/baseq3/scripts but finds none of their images (they sit in
# textures/oly beside it, not under fs/baseq3: "Couldn't find image for
# shader textures/oly/..." in bsp.log), and an image it cannot find is
# 64 x 64 to it. It writes texture coordinates in units of that size, and
# the engine spreads them over the real image whatever its size.
# build_stadium.sh stops if q3map2 ever finds the fitted image.
Q3MAP2_IMAGE_PX = 64


def fitted(tex, x0, y0, x1, y1, px=Q3MAP2_IMAGE_PX):
    """O-54: a texture for a box's top face showing its image once over the
    rectangle (x0, y0)-(x1, y1), not tiled at the usual 0.5 units a texel.
    q3map2's Quake texture axes on a floor are s = x / scale + shift and
    t = -y / scale + shift, in texels of the image as q3map2 sizes it: px,
    Q3MAP2_IMAGE_PX for ours, the real size for a stock image it finds
    (O-60: the jump pads' 256). The scales are the sides over px and the
    shifts put the image's middle on the rectangle's (the images used are
    near enough symmetric that their flip in t does not show). A rectangle
    that is not square stretches the image to fit."""
    n = px
    ks, kt = (x1 - x0) / n, (y1 - y0) / n
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    return (tex, (n / 2 - cx / ks) % n, (n / 2 + cy / kt) % n, ks, kt)


# O-60: stock images q3map2 finds, at their real size (see fitted())
JUMPPAD_PX = 256          # sfx/bouncepad01_block17: one pad ring per image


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



def lerp(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)


def octagon(cx, cy, r):
    return [(cx + r * math.cos(math.radians(22.5 + 45 * i)), cy + r * math.sin(math.radians(22.5 + 45 * i)))
            for i in range(8)]



# O-24: each run-up is closed behind its start by a pen (pen()): a wall across
# the back and a short one down each side, with playerclip above it, so no
# run-up is longer than chosen here. The game checks the same start areas
# (the station's "back"), for whoever goes round a wall.
START_BACK = 64      # runways: the start flag stands this far in front of the back wall
TRACK_BACK = 96      # 100 m, hurdles, time trial: a 3 m start box behind the start line
PEN_WALL, PEN_SIDE, PEN_HEIGHT, PEN_CLIP = 16, 48, 64, 256


def pen(m, back, y0, y1):
    """O-24: closes a run-up (along +x, y0 to y1 wide) behind x = back: a
    painted wall across the back and a short one down each side, and
    playerclip above them so nobody jumps over."""
    for x0, wy0, x1, wy1 in ((back - PEN_WALL, y0 - PEN_WALL, back, y1 + PEN_WALL),
                             (back, y0 - PEN_WALL, back + PEN_SIDE, y0),
                             (back, y1, back + PEN_SIDE, y1 + PEN_WALL)):
        m.box(x0, wy0, ZGRASS, x1, wy1, ZG + PEN_HEIGHT, T["barrier"], detail=True)
        m.box(x0, wy0, ZG + PEN_HEIGHT, x1, wy1, ZG + PEN_CLIP, T["clip"], detail=True)


def pt(x, y, z=ZG, yaw=0):
    """A station point: a standing position (floor + 24) and the direction of travel."""
    return {"x": x, "y": y, "z": z + EYE, "yaw": yaw}

