"""Rocket stacking (O-56): two long lanes of slide floor in the park's second
row, column 1, both running north (+y, yaw 90) from a start box:

    x:  west lane (-4352..-3712)    middle               east lane (-2752..-2112)
    y 22016..22272  the wall (32 m)                       the 45 degree ramp (16 m), height scale east of it
    y 21632..22016  stack zone      (striped)             stack zone
    y 15200..21632  slide floor, 201 m                    slide floor
    y 15104..15200  start box       arrival, pads          start box

The slide floor accelerates while a player is slower than a rocket (the
event's .slickAccelSpeed is the rocket's speed), so a player can match the
rockets' speed and fire the run's 8 rockets ahead: they fly along with the
player and go off together at the wall or the ramp. The numbers are rules
(docs/olympics/BACKLOG.md, O-56): g_oly_ev_weapon.c OLY_STACK_ZONE matches
ZONE. Outdoors, no lights: the stadium's sun and ambient light them.
"""
from .kit import *
from .park import PLOTS

PLOT = PLOTS["rocketstack"]
NORTH = 90

LANE_HALF = 320                          # lanes 20 m wide
WALL_X = PLOT[0] + 704                   # the wall lane's middle (stackwall)
RAMP_X = PLOT[2] - 704                   # the ramp lane's middle (stackramp)
BACK = PLOT[1] + 512                     # the start box's back wall
START = BACK + TRACK_BACK                # the start line (a 3 m box behind it)
END = PLOT[3] - 512                      # the wall's face, the ramp's foot
ZONE = 384                               # the stack zone: 12 m before END (OLY_STACK_ZONE)
STRIPE = 32                              # its stripes across the lane, 1 m each
EDGE = 16                                # white edge lines along the lanes
WALL_DEPTH, WALL_HEIGHT = 256, 1024      # the wall: 8 m thick, 32 m high
RAMP_RUN = PLOT[3] - END                 # the ramp: 45 degrees, 16 m up over 16 m
SCALE_W = 64                             # the height scale: a 2 m column east of the ramp lane
SCALE_X = RAMP_X + LANE_HALF + 96
SCALE_LOW, SCALE_LOW_TOP = 64, 2048      # bands of 2 m up to 64 m,
SCALE_HIGH = 256                         # then of 8 m up to the sky
RETURN_Y = END - 768                     # the pads back to the start box, beside each lane
WALL_TEX = "base_wall/concrete"


def _lane(m, cx):
    """A lane: concrete start box, slide floor, striped zone, white edges."""
    x0, x1 = cx - LANE_HALF, cx + LANE_HALF
    m.box(x0, BACK, ZGRASS, x1, START, ZG, T["plaza"], detail=True)
    m.box(x0 + EDGE, START, ZGRASS, x1 - EDGE, START + EDGE, ZG, T["slide_edge"], detail=True)
    m.box(x0 + EDGE, START + EDGE, ZGRASS, x1 - EDGE, END - ZONE, ZG, T["slide"], detail=True)
    m.box(x0 + EDGE, END - ZONE, ZGRASS, x1 - EDGE, END - ZONE + EDGE, ZG, T["slide_edge"], detail=True)
    for k, y in enumerate(range(END - ZONE + EDGE, END, STRIPE)):
        m.box(x0 + EDGE, y, ZGRASS, x1 - EDGE, min(y + STRIPE, END), ZG,
              T["slide_lane"] if k % 2 == 0 else T["slide"], detail=True)
    for ex0 in (x0, x1 - EDGE):
        m.box(ex0, START, ZGRASS, ex0 + EDGE, END, ZG, T["slide_edge"], detail=True)
    # the start box's pen: a wall across the back and stubs down the sides, playerclip over them
    for r in ((x0 - PEN_WALL, BACK - PEN_WALL, x1 + PEN_WALL, BACK),
              (x0 - PEN_WALL, BACK, x0, BACK + PEN_SIDE), (x1, BACK, x1 + PEN_WALL, BACK + PEN_SIDE)):
        m.box(r[0], r[1], ZGRASS, r[2], r[3], ZG + PEN_HEIGHT, T["barrier"], detail=True)
        m.box(r[0], r[1], ZG + PEN_HEIGHT, r[2], r[3], ZG + PEN_CLIP, T["clip"], detail=True)


def _return_pad(m, x, y, target):
    h = 48
    m.box(x - h, y - h, ZGRASS, x + h, y + h, ZG + 4, "oly/pad_stack", detail=True)
    trig = []
    m.box(x - h, y - h, ZG + 4, x + h, y + h, ZG + 68, T["trigger"], entity=trig)
    m.entity("trigger_teleport", trig, target=target)


def _scale(m):
    """The height scale beside the ramp: bands of 2 m to 64 m, then of 8 m to the sky."""
    y0, y1 = END - SCALE_W // 2, END + SCALE_W // 2
    z, k = ZGRASS, 0
    while z < ZSKY - SCALE_HIGH:
        step = SCALE_LOW if z < ZG + SCALE_LOW_TOP else SCALE_HIGH
        top = (ZG if z == ZGRASS else z) + step
        m.box(SCALE_X, y0, z, SCALE_X + SCALE_W, y1, top, T["band_a"] if k % 2 == 0 else T["band_b"], detail=True)
        z, k = top, k + 1


def build(m):
    for cx, name in ((WALL_X, "stackwall"), (RAMP_X, "stackramp")):
        _lane(m, cx)
        m.entity("misc_teleporter_dest", targetname=name + "_start",
                 origin="%d %d %d" % (cx, BACK + TRACK_BACK // 2, ZG + 40), angle="90")
        side = -1 if name == "stackwall" else 1
        _return_pad(m, cx + side * (LANE_HALF + 160), RETURN_Y, name + "_start")
    x0, x1 = WALL_X - LANE_HALF, WALL_X + LANE_HALF
    m.box(x0, END, ZGRASS, x1, END + WALL_DEPTH, ZG + WALL_HEIGHT, WALL_TEX, top=T["apron"], detail=True)
    x0, x1 = RAMP_X - LANE_HALF, RAMP_X + LANE_HALF
    m.box(x0, END, ZGRASS, x1, END + RAMP_RUN, ZG, T["apron"], detail=True)
    m.ramp(x0, x1, END, END + RAMP_RUN, ZG, ZG + RAMP_RUN, T["apron"], detail=True)
    _scale(m)
    return {
        "stackwall": {"start": pt(WALL_X, START, ZG, NORTH), "mark": pt(WALL_X, END - ZONE, ZG, NORTH),
                      "width": LANE_HALF - 16, "back": TRACK_BACK},
        "stackramp": {"start": pt(RAMP_X, START, ZG, NORTH), "mark": pt(RAMP_X, END - ZONE, ZG, NORTH),
                      "width": LANE_HALF - 16, "back": TRACK_BACK},
    }


def plan(rect, text):
    for cx in (WALL_X, RAMP_X):
        rect((cx - LANE_HALF, BACK, cx + LANE_HALF, START), "#bdb8ae")
        rect((cx - LANE_HALF, START, cx + LANE_HALF, END - ZONE), "#9a86c8")
        rect((cx - LANE_HALF, END - ZONE, cx + LANE_HALF, END), "#e8d23a")
    rect((WALL_X - LANE_HALF, END, WALL_X + LANE_HALF, END + WALL_DEPTH), "#777")
    rect((RAMP_X - LANE_HALF, END, RAMP_X + LANE_HALF, END + RAMP_RUN), "#bdb8ae", None, "#555")
    rect((SCALE_X, END - SCALE_W // 2, SCALE_X + SCALE_W, END + SCALE_W // 2), "#222")
    text(WALL_X, (START + END) / 2, "Muro")
    text(RAMP_X, (START + END) / 2, "Rampa")
