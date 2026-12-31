"""The Olympic park (O-28): open ground north of the stadium, with one plot
reserved for each family of the new events, a paved walk along their south
ends, and teleporters between the lobby and every plot.

    west                                                             east
    | range (aim) | tower (weapon) | jumps | circuit (course) | rink (ice) |
    +-------------------------- the walk ----------------------------------+
                             (the stadium, south)

Each plot is its family's own module (range.py, tower.py, jumps.py,
circuit.py, rink.py): it builds inside PLOT and returns its stations. What
every plot gets from here: its floor's border, an arrival point at its south
end (ARRIVAL, where the lobby's teleporter lands, facing north) and a pad
back to the lobby beside it.
"""
from .kit import *
from . import bowl, infield

PARK_Y0 = 6400            # the plots' south edge; the stadium's plaza ends at bowl.HY1 (6048)
PARK_Y1 = 14336           # their north edge
PARK2_Y0, PARK2_Y1 = 14592, 22528   # O-55..O-60: a second row of plots north of the first, same columns
PLOT_W, PLOT_GAP = 3008, 224
PARK2_Y0, PARK2_Y1 = 14592, 22528   # O-55..O-60: a second row of plots north of the first
WALK = (bowl.HX0 + 192, 6080, bowl.HX1 - 192, 6336)

# the map's bounds with the park: its walls and lid are sky
HX0, HX1 = bowl.HX0, bowl.HX1
HY0, HY1 = bowl.HY0, PARK2_Y1 + 256
HULL = (HX0, HY0, HX1, HY1)


def _plot(k):
    x0 = bowl.HX0 + 192 + k * (PLOT_W + PLOT_GAP)
    return (x0, PARK_Y0, x0 + PLOT_W, PARK_Y1)


def _plot2(k, k1=None):
    """A plot of the second row, columns k to k1 (the first row's x)."""
    return (_plot(k)[0], PARK2_Y0, _plot(k if k1 is None else k1)[2], PARK2_Y1)


# family -> plot, west to east (the event agents of O-29 to O-32 build in these)
PLOTS = {
    "aim": _plot(0),       # shooting range, range.py (O-32)
    "weapon": _plot(1),    # climbing tower and rocket field, tower.py (O-31)
    "jump": _plot(2),      # jump venue, jumps.py (O-30)
    "course": _plot(3),    # park circuit, circuit.py (O-29)
    "ice": _plot(4),       # ice rink, rink.py (O-29's ice races)
    "halfpipe": _plot2(0),  # O-55: skate halfpipe, halfpipe.py
    "rocketstack": _plot2(1),  # O-56: rocket stacking, wall and ramp lanes, stack.py
    "bfgtube": _plot2(4),  # O-58: the BFG tube, bfgtube.py
}
PLOTS["bobsleigh"] = _plot2(2, 3)   # O-57: the ice chute, bobsleigh.py (second row, columns 2 and 3)
assert PLOTS["ice"][2] <= bowl.HX1 - 192
assert all(p[1] > WALK[3] for p in PLOTS.values())
assert PLOTS["rocketstack"][1] > PARK_Y1

PAD = 96                  # teleporter pads, 96 x 96
LOBBY_PADS_X = -3776      # in the lobby, west of the spawns, one per plot
LOBBY_PADS_Y = {"aim": -448, "weapon": -224, "jump": 0, "course": 224, "ice": 448, "halfpipe": -672}
LOBBY_DEST = (-3584, 0)   # where the pads in the plots land, facing the field
PAD_TEX = {"aim": "oly/pad_red", "weapon": "oly/pad_orange", "jump": "oly/pad_yellow", "course": "oly/pad_green",
           "ice": "oly/pad_ice", "halfpipe": "oly/pad_purple"}

# the tints of the pads, added to the stadium's shaders (shaders.py)
PAD_TINTS = (("pad_red", "0.85 0.2 0.15"), ("pad_orange", "0.95 0.55 0.15"), ("pad_yellow", "0.95 0.85 0.2"),
             ("pad_green", "0.25 0.75 0.3"), ("pad_ice", "0.6 0.85 1.0"),
             ("pad_purple", "0.6 0.35 0.9"))


# the floor's height where the lobby's teleporter lands, for plots whose
# arrival is not on the ground (O-55: the halfpipe's deck, halfpipe.Z_START)
ARRIVAL_Z = {"halfpipe": ZG + 448}
LOBBY_PADS_Y["rocketstack"] = -896   # O-56, past the sunshade's mast at -768
PAD_TEX["rocketstack"] = "oly/pad_stack"  # O-56
PAD_TINTS += (("pad_stack", "0.95 0.3 0.6"),)  # O-56: rocket stacking, pink
LOBBY_PADS_XY = {"bobsleigh": (-3520, -512)}   # second row's pads: east of the first row's column
PAD_TEX["bobsleigh"] = "oly/pad_bob"
PAD_TINTS += (("pad_bob", "0.15 0.55 0.65"),)   # O-57: teal
LOBBY_PADS_Y["bfgtube"] = -1120  # O-58
PAD_TEX["bfgtube"] = "oly/pad_lime"  # O-58
PAD_TINTS += (("pad_lime", "0.65 0.95 0.15"),)  # O-58


def arrival(family):
    """Where the lobby's teleporter lands in a plot: (x, y), facing north."""
    x0, y0, x1, y1 = PLOTS[family]
    return ((x0 + x1) // 2, y0 + 384)


def lobby_pad(family):
    """Where a plot's pad stands in the lobby."""
    return LOBBY_PADS_XY.get(family) or (LOBBY_PADS_X, LOBBY_PADS_Y[family])


def _pad(m, x, y, tex, target, z=ZG):
    """A teleporter pad: a coloured slab flush with the floor (at z) and a trigger on it."""
    h = PAD // 2
    m.box(x - h, y - h, z - 8, x + h, y + h, z + 4, tex, detail=True)
    trig = []
    m.box(x - h, y - h, z + 4, x + h, y + h, z + 68, T["trigger"], entity=trig)
    m.entity("trigger_teleport", trig, target=target)


def build(m):
    """The walk, the plots' borders, and the teleporters both ways."""
    m.box(WALK[0], WALK[1], ZGRASS, WALK[2], WALK[3], ZG, T["plaza"], detail=True)
    for family, (x0, y0, x1, y1) in PLOTS.items():
        # a white line round the plot, flush with the floor
        for r in ((x0, y0, x1, y0 + 8), (x0, y1 - 8, x1, y1), (x0, y0 + 8, x0 + 8, y1 - 8), (x1 - 8, y0 + 8, x1, y1 - 8)):
            m.box(r[0], r[1], ZGRASS, r[2], r[3], ZG - 4, T["line"], detail=True)
        ax, ay = arrival(family)
        az = ARRIVAL_Z.get(family, ZG)
        m.entity("misc_teleporter_dest", targetname="park_" + family, origin="%d %d %d" % (ax, ay, az + 40),
                 angle="90")
        _pad(m, *lobby_pad(family), PAD_TEX[family], "park_" + family)
        _pad(m, ax + 320, ay - 128, PAD_TEX[family], "park_lobby", az)
    m.entity("misc_teleporter_dest", targetname="park_lobby",
             origin="%d %d %d" % (LOBBY_DEST[0], LOBBY_DEST[1], ZG + 40), angle="0")


def plan(rect, text):
    """The park on the plan (rect and text draw on the ground floor)."""
    rect(WALK, "#bdb8ae")
    names = {"aim": "Tiro (O-32)", "weapon": "Torre y cohetes (O-31)", "jump": "Saltos (O-30)",
             "course": "Circuito (O-29)", "ice": "Pista de hielo (O-29)", "halfpipe": "Halfpipe (O-55)"}
    colours = {"aim": "#e0a090", "weapon": "#e8b878", "jump": "#e8dc88", "course": "#9fd39f", "ice": "#bfe3ef", "halfpipe": "#c8b0f0"}
    names["rocketstack"], colours["rocketstack"] = "Cohetes apilados (O-56)", "#f0a8c8"
    names["bfgtube"] = "Tubo BFG (O-58)"
    colours["bfgtube"] = "#d4ef9a"
    for family, r in PLOTS.items():
        rect(r, colours.get(family, "#cfe6ea"), None, "#555")
        text((r[0] + r[2]) / 2, r[3] - 400, names.get(family, family))
        ax, ay = arrival(family)
        rect((ax - 48, ay - 48, ax + 48, ay + 48), "#333")
        lx, ly = lobby_pad(family)
        rect((lx - 48, ly - 48, lx + 48, ly + 48), colours.get(family, "#4aa"), None, "#333")
