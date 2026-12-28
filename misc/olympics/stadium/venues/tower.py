"""The climbing tower and rocket field (O-31's weapon events), in the park's
weapon plot. Everything runs north (+y, yaw 90) from the plot's south end:

    x:   west column (-4448..-3936)  middle (-3488..-2976)   east: rpcombo corridor, rocket tunnel
    y 7584  gjlong runway + field      rjlong field            rpcombo: start box, strip, 20 m wall
    y 10880 pctime wall (24 m)         rjdouble wall (48 m)    rjtunnel: 128 m channel
    y 12416 pcledges wall (32 m)       pcheight wall (64 m)
                                       gjplatform (8 m, 16 m)

The numbers are rules (docs/olympics/BACKLOG.md, O-31): the code in
g_oly_ev_weapon.c reads the stations, and OLY_RP_STRIP_FROM/TO there match
RP_STRIP here. The climbing walls carry a height scale (a band every 2 m).
Outdoors, no lights: the stadium's sun and ambient light it.
"""
from .kit import *
from .park import PLOTS

PLOT = PLOTS["weapon"]
NORTH = 90

# west and middle columns: lanes and walls 16 m wide
WEST = (-4448, -3936)
MID = (-3488, -2976)

# rjlong: from standing at the flag, the line 3 m ahead, an 64 m field
RJL_BACK, RJL_START, RJL_LINE = 7584, 7648, 7744
RJL_FIELD = 2048
# gjlong: 20 m from the back wall to the line, the same field
GJL_BACK, GJL_START = 7584, 7648
GJL_LINE = GJL_BACK + 640
FIELD_STEP = 160                # a line across the fields every 5 m from the take-off line; a wide one every 10 m

# climbing walls: (x0, x1), face y, depth, height
RJD_WALL = (MID, 10368, 256, 1536)     # rjdouble: 48 m, out of reach (a good double is ~16-20 m)
PCH_WALL = (MID, 11520, 256, 2048)     # pcheight: 64 m, out of reach in the 5 s
PCT_WALL = (WEST, 10880, 256, 768)     # pctime: 24 m to the top
PCL_WALL = (WEST, 12416, 256, 1024)    # pcledges: 32 m to the top
WALL_START = 96                         # the flag stands this far from the face
BAND = 64                               # the height scale: a band every 2 m

# pcledges: a full width ledge at 8 m; overhangs at 16 m (gap at the east end)
# and 24 m (gap at the west end) that stick out 4 m; playerclip round the
# rest of the block, so the only way up is the face
PCL_LEDGE = (256, 48)                   # top, depth
PCL_OVERHANGS = ((512, "east"), (768, "west"))
PCL_OVER_DEPTH, PCL_GAP, PCL_SLAB = 128, 160, 32
PCL_CLIP = 64                           # thicker than plasma's 20 u splash: nobody climbs the sides or back

# gjplatform: two platforms 12 m wide, one behind the other
GJP_X = (-3424, -3040)
GJP_START = 12384
GJP_LOW = (12544, 12800, 256)           # y0, y1, top: 8 m, one grenade jump (~13 m max)
GJP_HIGH = (12800, 13056, 512)          # 16 m: a second jump from the low one

# rpcombo: start box, 23 m run-up, 16 m striped strip, 12 m to a 20 m wall
RP_X = (-2624, -2240)
RP_BACK, RP_START = 7520, 7616
RP_STRIP = (736, 1248)                  # from the start line (g_oly_ev_weapon.c OLY_RP_STRIP_FROM/TO)
RP_WALL_Y, RP_WALL_H, RP_TOP_DEPTH = 9248, 640, 256
RP_FINISH = 64                          # the finish line, this far onto the wall's top
RP_SIDE, RP_SIDE_CLIP = 128, 1024       # corridor walls: painted to 4 m, playerclip above

# rjtunnel: 8 m wide, 8 m high (a playerclip lid: the sun still gets in), 128 m
RT_X = (-2080, -1824)
RT_BACK, RT_START = 7520, 7616
RT_LENGTH = 4096
RT_EXIT = RT_START + RT_LENGTH
RT_RUNOUT = 384
RT_HEIGHT = 256
RT_MARK_STEP = 1024                     # a line across the floor every 32 m

WALL = 32


def _pave(m, x0, y0, x1, y1, tex):
    m.box(x0, y0, ZGRASS, x1, y1, ZG, tex, detail=True)


def _pave_lines(m, x0, x1, y0, y1, tex, lines):
    """Paves y0..y1 with tex, and white lines (y, width) across it."""
    y = y0
    for ly, w in sorted(lines):
        if ly > y:
            _pave(m, x0, y, x1, ly, tex)
        _pave(m, x0, ly, x1, ly + w, T["line"])
        y = ly + w
    if y < y1:
        _pave(m, x0, y, x1, y1, tex)


def _field_lines(line, length):
    out = []
    for k in range(1, length // FIELD_STEP + 1):
        y = line + k * FIELD_STEP
        w = 8 if k % 2 == 0 else 4
        if y + w <= line + length:
            out.append((y - w // 2, w))
    return out


def _pen_y(m, back, x0, x1):
    """O-24's pen for a run-up along +y: a painted wall across y = back and a
    short one up each side, with playerclip above them."""
    for bx0, by0, bx1, by1 in ((x0 - PEN_WALL, back - PEN_WALL, x1 + PEN_WALL, back),
                               (x0 - PEN_WALL, back, x0, back + PEN_SIDE),
                               (x1, back, x1 + PEN_WALL, back + PEN_SIDE)):
        m.box(bx0, by0, ZGRASS, bx1, by1, ZG + PEN_HEIGHT, T["barrier"], detail=True)
        m.box(bx0, by0, ZG + PEN_HEIGHT, bx1, by1, ZG + PEN_CLIP, T["clip"], detail=True)


def _scale_wall(m, x0, x1, y0, y1, height):
    """A climbing wall with a height scale: bands of 2 m in turn, concrete on top."""
    for k in range(height // BAND):
        top = ZG + BAND * (k + 1)
        m.box(x0, y0, ZGRASS if k == 0 else ZG + BAND * k, x1, y1, top,
              T["band_a"] if k % 2 == 0 else T["band_b"], top=T["apron"] if top == ZG + height else None,
              detail=True)


def _wall(m, spec):
    (x0, x1), face, depth, height = spec
    _scale_wall(m, x0, x1, face, face + depth, height)
    _pave(m, x0, face - 256, x1, face, T["apron"])


def _wall_station(spec, extra=None):
    (x0, x1), face, depth, height = spec
    cx = (x0 + x1) // 2
    st = {"start": pt(cx, face - WALL_START, ZG, NORTH), "mark": pt(cx, face + 32, ZG + height, NORTH),
          "width": (x1 - x0) // 2, "spawns": _spawns(cx, face - WALL_START - 64)}
    st.update(extra or {})
    return st


def _spawns(cx, y, step=96):
    return [pt(cx + dx, y, ZG, NORTH) for dx in (-step, step, -2 * step, 2 * step)]


def _rjlong(m):
    x0, x1 = MID
    _pen_y(m, RJL_BACK, x0, x1)
    _pave(m, x0, RJL_BACK, x1, RJL_LINE - 16, T["track"])
    _pave(m, x0, RJL_LINE - 16, x1, RJL_LINE, T["line"])
    _pave_lines(m, x0, x1, RJL_LINE, RJL_LINE + RJL_FIELD, T["apron"], _field_lines(RJL_LINE, RJL_FIELD))
    cx = (x0 + x1) // 2
    return {"start": pt(cx, RJL_START, ZG, NORTH), "mark": pt(cx, RJL_LINE, ZG, NORTH), "width": (x1 - x0) // 2,
            "back": RJL_START - RJL_BACK, "spawns": _spawns(cx, RJL_START)}


def _gjlong(m):
    x0, x1 = WEST
    _pen_y(m, GJL_BACK, x0, x1)
    _pave(m, x0, GJL_BACK, x1, GJL_LINE - 16, T["track"])
    _pave(m, x0, GJL_LINE - 16, x1, GJL_LINE, T["line"])
    _pave_lines(m, x0, x1, GJL_LINE, GJL_LINE + RJL_FIELD, T["apron"], _field_lines(GJL_LINE, RJL_FIELD))
    cx = (x0 + x1) // 2
    return {"start": pt(cx, GJL_START, ZG, NORTH), "mark": pt(cx, GJL_LINE, ZG, NORTH), "width": (x1 - x0) // 2,
            "back": GJL_START - GJL_BACK, "spawns": _spawns(cx, GJL_START)}


def _pcledges(m):
    (x0, x1), face, depth, height = PCL_WALL
    _wall(m, PCL_WALL)
    top, d = PCL_LEDGE
    m.box(x0, face - d, ZG + top - PCL_SLAB, x1, face, ZG + top, T["facade"], top=T["apron"], detail=True)
    for z, gap in PCL_OVERHANGS:
        ox0, ox1 = (x0, x1 - PCL_GAP) if gap == "east" else (x0 + PCL_GAP, x1)
        m.box(ox0, face - PCL_OVER_DEPTH, ZG + z - PCL_SLAB, ox1, face, ZG + z, T["facade"], top=T["apron"],
              detail=True)
    # playerclip round the sides (out past the overhangs) and the back
    zc = ZG + height + 256
    y0c = face - PCL_OVER_DEPTH - 128
    m.box(x0 - PCL_CLIP, y0c, ZGRASS, x0, face + depth + PCL_CLIP, zc, T["clip"], detail=True)
    m.box(x1, y0c, ZGRASS, x1 + PCL_CLIP, face + depth + PCL_CLIP, zc, T["clip"], detail=True)
    m.box(x0, face + depth, ZGRASS, x1, face + depth + PCL_CLIP, zc, T["clip"], detail=True)
    # the clip's foot drawn on the floor
    for r in ((x0 - PCL_CLIP, y0c, x0, face), (x1, y0c, x1 + PCL_CLIP, face)):
        m.box(r[0], r[1], ZGRASS, r[2], r[3], ZG - 4, T["line"], detail=True)
    return _wall_station(PCL_WALL)


def _gjplatform(m):
    x0, x1 = GJP_X
    for y0, y1, top in (GJP_LOW, GJP_HIGH):
        m.box(x0, y0, ZGRASS, x1, y1, ZG + top, T["facade"], top=T["apron"], detail=True)
    _pave(m, MID[0], GJP_START - 160, MID[1], GJP_LOW[0], T["apron"])
    cx = (x0 + x1) // 2
    return {"start": pt(cx, GJP_START, ZG, NORTH), "mark": pt(cx, (GJP_HIGH[0] + GJP_HIGH[1]) // 2, ZG + GJP_HIGH[2],
                                                                NORTH),
            "width": (x1 - x0) // 2, "spawns": _spawns(cx, GJP_START - 64)}


def _rpcombo(m):
    x0, x1 = RP_X
    cx = (x0 + x1) // 2
    _pen_y(m, RP_BACK, x0, x1)
    s0, s1 = RP_START + RP_STRIP[0], RP_START + RP_STRIP[1]
    _pave(m, x0, RP_BACK, x1, RP_START - 16, T["track"])
    _pave(m, x0, RP_START - 16, x1, RP_START, T["line"])
    _pave(m, x0, RP_START, x1, s0, T["track"])
    _pave(m, x0, s0, x1, s1, T["hurdle"])
    _pave(m, x0, s1, x1, RP_WALL_Y, T["track"])
    # corridor walls from the start line to the end of the wall's top
    end = RP_WALL_Y + RP_TOP_DEPTH
    for wx0, wx1 in ((x0 - WALL, x0), (x1, x1 + WALL)):
        m.box(wx0, RP_START, ZGRASS, wx1, RP_WALL_Y, ZG + RP_SIDE, T["barrier"], detail=True)
        m.box(wx0, RP_START, ZG + RP_SIDE, wx1, RP_WALL_Y, ZG + RP_SIDE_CLIP, T["clip"], detail=True)
        m.box(wx0, RP_WALL_Y, ZG + RP_WALL_H, wx1, end, ZG + RP_SIDE_CLIP, T["clip"], detail=True)
    _scale_wall(m, x0 - WALL, x1 + WALL, RP_WALL_Y, end, RP_WALL_H)
    return {"start": pt(cx, RP_START, ZG, NORTH), "mark": pt(cx, RP_WALL_Y + RP_FINISH, ZG + RP_WALL_H, NORTH),
            "width": (x1 - x0) // 2, "back": TRACK_BACK,
            "spawns": [pt(cx + dx, RP_START - 48, ZG, NORTH) for dx in (-96, 96, -160, 160)]}


def _rjtunnel(m):
    x0, x1 = RT_X
    cx = (x0 + x1) // 2
    end = RT_EXIT + RT_RUNOUT
    _pen_y(m, RT_BACK, x0, x1)
    _pave(m, x0, RT_BACK, x1, RT_START - 16, T["track"])
    lines = [(RT_START - 16, 16), (RT_EXIT, 16)] + [(RT_START + k * RT_MARK_STEP - 2, 4)
                                                     for k in range(1, RT_LENGTH // RT_MARK_STEP)]
    _pave_lines(m, x0, x1, RT_START - 16, end, T["track"], lines)
    for wx0, wx1 in ((x0 - WALL, x0), (x1, x1 + WALL)):
        m.box(wx0, RT_START, ZGRASS, wx1, end, ZG + RT_HEIGHT, T["barrier"], detail=True)
    m.box(x0 - WALL, RT_START, ZG + RT_HEIGHT, x1 + WALL, end, ZG + RT_HEIGHT + 64, T["clip"], detail=True)
    return {"start": pt(cx, RT_START, ZG, NORTH), "mark": pt(cx, RT_EXIT, ZG, NORTH), "width": (x1 - x0) // 2,
            "back": TRACK_BACK, "spawns": [pt(cx + dx, RT_START - 48, ZG, NORTH) for dx in (-64, 64, -32, 32)]}


def build(m):
    """The venue's geometry, inside PLOT; returns its stations ({event: station})."""
    st = {"rjlong": _rjlong(m), "gjlong": _gjlong(m)}
    for name, spec in (("rjdouble", RJD_WALL), ("pcheight", PCH_WALL), ("pctime", PCT_WALL)):
        _wall(m, spec)
        st[name] = _wall_station(spec)
    st["pcledges"] = _pcledges(m)
    st["gjplatform"] = _gjplatform(m)
    st["rpcombo"] = _rpcombo(m)
    st["rjtunnel"] = _rjtunnel(m)
    for s in st.values():
        for p in [s["start"], s["mark"]] + s.get("spawns", []):
            assert PLOT[0] < p["x"] < PLOT[2] and PLOT[1] < p["y"] < PLOT[3], p
    return st


def plan(rect, text):
    """The venue on the plan."""
    for (x0, x1), back, line in ((MID, RJL_BACK, RJL_LINE), (WEST, GJL_BACK, GJL_LINE)):
        rect((x0, back, x1, line), "#c0503a")
        rect((x0, line, x1, line + RJL_FIELD), "#bdb8ae")
    text(sum(MID) / 2, RJL_LINE + 600, "rjlong")
    text(sum(WEST) / 2, GJL_LINE + 600, "gjlong")
    for spec, name in ((RJD_WALL, "rjdouble 48 m"), (PCH_WALL, "pcheight 64 m"), (PCT_WALL, "pctime 24 m"),
                       (PCL_WALL, "pcledges 32 m")):
        (x0, x1), face, depth, height = spec
        rect((x0, face, x1, face + depth), "#555")
        text((x0 + x1) / 2, face - 200, name)
    rect((GJP_X[0], GJP_LOW[0], GJP_X[1], GJP_LOW[1]), "#999")
    rect((GJP_X[0], GJP_HIGH[0], GJP_X[1], GJP_HIGH[1]), "#666")
    text(sum(GJP_X) / 2, GJP_HIGH[1] + 200, "gjplatform")
    x0, x1 = RP_X
    rect((x0, RP_BACK, x1, RP_WALL_Y), "#c0503a")
    rect((x0, RP_START + RP_STRIP[0], x1, RP_START + RP_STRIP[1]), "#f0c020")
    rect((x0 - WALL, RP_WALL_Y, x1 + WALL, RP_WALL_Y + RP_TOP_DEPTH), "#555")
    text((x0 + x1) / 2, RP_WALL_Y + 500, "rpcombo")
    x0, x1 = RT_X
    rect((x0 - WALL, RT_START, x1 + WALL, RT_EXIT + RT_RUNOUT), "#2a4f9f")
    rect((x0, RT_BACK, x1, RT_EXIT + RT_RUNOUT), "#c0503a")
    text((x0 + x1) / 2, RT_EXIT + 700, "rjtunnel")
