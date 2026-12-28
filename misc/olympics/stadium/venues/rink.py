"""The ice rink (O-28, for O-29's ice races): a sheet of ice with low boards
round it, open at the south end where players arrive. The ice is our own
shader textures/oly/ice with surfaceparm slick (shaders.py), so the floor
slides like the ice platform's. O-29 puts its lanes, bends and gates on it
(gates go in the station file; see docs/olympics/BACKLOG.md, O-28).
"""
from .kit import *
from .park import PLOTS

PLOT = PLOTS["ice"]
x0, y0, x1, y1 = PLOT
RINK = (x0 + 256, y0 + 768, x1 - 256, y1 - 256)   # 78 x 216 m of ice
BOARD_H = 48
ENTRY = 512                                       # the gap in the south boards


def build(m):
    rx0, ry0, rx1, ry1 = RINK
    m.box(rx0, ry0, ZGRASS, rx1, ry1, ZG, T["ice_slick"], detail=True)
    cx = (rx0 + rx1) // 2
    for r in ((rx0 - 16, ry1, rx1 + 16, ry1 + 16), (rx0 - 16, ry0, rx0, ry1), (rx1, ry0, rx1 + 16, ry1),
              (rx0 - 16, ry0 - 16, cx - ENTRY // 2, ry0), (cx + ENTRY // 2, ry0 - 16, rx1 + 16, ry0)):
        m.box(r[0], r[1], ZGRASS, r[2], r[3], ZG + BOARD_H, T["barrier"], top=T["facade"], detail=True)
    return {}


def plan(rect, text):
    rect(RINK, "#eef8fb", None, "#2a4f9f")
    text((x0 + x1) / 2, y1 - 400, "Pista de hielo (O-29)")
