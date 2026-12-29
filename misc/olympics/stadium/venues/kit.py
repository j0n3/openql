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
    "tunnel_wall": "base_wall/concrete_darktrim_blue",
    "tunnel_ceiling": "base_wall/concrete_dark",
    "tunnel_lamp": "oly/tunnel_lamp",              # and the lamps' panels: fullbright, no light of their own
}

# ---------------------------------------------------------------- layout
ZB = -704                 # basement floor
ZG = 0                    # top of tracks and paved areas; grass is 8 lower
ZGRASS = ZG - 8
ZSKY = 4096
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


def write_tga(path, rgb, size=8):
    """A solid uncompressed 24-bit TGA, size x size."""
    header = bytes([0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, size, 0, size, 0, 24, 0])
    with open(path, "wb") as f:
        f.write(header + bytes([rgb[2], rgb[1], rgb[0]]) * (size * size))

