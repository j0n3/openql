"""The ice rink (O-28, with O-29's ice races): a sheet of ice with low boards
round it, open at the south end where players arrive. The ice is our own
shader textures/oly/ice with surfaceparm slick (shaders.py), so the floor
slides like the ice platform's.

O-29 puts two races on it, both started standing on a concrete mat (nobody
can stand still on ice) at the south end:
- 100 m on ice (west): a straight lane, then 108 m of ice to slide out on;
  a divider board keeps it apart from the circuit.
- the ice circuit (east): three lanes between two islands, two hairpins;
  up the first lane, round, down the middle one, round, up the last.
The numbers are in docs/olympics/BACKLOG.md (O-29).
"""
from .kit import *
from .park import PLOTS
from .circuit import gate, rpen, pave

PLOT = PLOTS["ice"]
x0, y0, x1, y1 = PLOT
RINK = (x0 + 256, y0 + 768, x1 - 256, y1 - 256)   # 78 x 216 m of ice
BOARD_H = 48
ISLAND_H = 128                                    # islands and dividers: higher than any jump
ENTRY = 512                                       # the gap in the south boards
RX0, RY0, RX1, RY1 = RINK

# 100 m on ice
IL_X0, IL_X1 = RX0 + 128, RX0 + 640               # the lane, 16 m wide
IL_CX = (IL_X0 + IL_X1) // 2
IL_START = RY0 + 256                              # the mat's north edge is the start line
IL_FINISH = IL_START + 3200                       # 100 m
DIVIDER = (IL_X1 + 32, IL_X1 + 64)                # the board between the races

# ice circuit: three lanes 14 m wide, two islands 7 m wide
IC_X = [DIVIDER[1] + k * 672 for k in range(3)]   # each lane's west edge; an island is east of the first two
IC_W, IC_ISLAND = 448, 224
IC_START = RY0 + 320                              # the mat in lane 1, its north edge the start line
IC_TOP = IC_START + 2112                          # island 1's north end, and the finish line in lane 3
IC_BOTTOM = IC_TOP - 1408                         # island 2's south end
IC_BEND = 448                                     # the hairpins' depth past the islands


def ic_cx(k):
    return IC_X[k] + IC_W // 2


assert IC_X[2] + IC_W == RX1, (IC_X, RX1)


def build(m):
    # the ice, with the two start mats and the finish lines flush in it. A
    # line on ice has grip, so each lies just past its finish (a player's
    # box reaches it as the player crosses the line)
    mats = [((RX0, RY0, DIVIDER[0], IL_START), T["apron"]),
            ((IC_X[0], RY0, IC_X[0] + IC_W, IC_START), T["apron"]),
            ((IL_X0, IL_FINISH + 16, IL_X1, IL_FINISH + 32), T["barrier"]),
            ((IC_X[2], IC_TOP + 16, IC_X[2] + IC_W, IC_TOP + 32), T["barrier"])]
    pave(m, RINK, mats, T["ice_slick"])
    cx = (RX0 + RX1) // 2
    for r in ((RX0 - 16, RY1, RX1 + 16, RY1 + 16), (RX0 - 16, RY0, RX0, RY1), (RX1, RY0, RX1 + 16, RY1),
              (RX0 - 16, RY0 - 16, cx - ENTRY // 2, RY0), (cx + ENTRY // 2, RY0 - 16, RX1 + 16, RY0)):
        m.box(r[0], r[1], ZGRASS, r[2], r[3], ZG + BOARD_H, T["barrier"], top=T["facade"], detail=True)

    def board(bx0, by0, bx1, by1):
        m.box(bx0, by0, ZGRASS, bx1, by1, ZG + ISLAND_H, T["barrier"], top=T["facade"], detail=True)

    # 100 m on ice: its start pen and the divider
    rpen(m, IL_CX, IL_START, 90, (IL_X1 - IL_X0) // 2, TRACK_BACK)
    board(DIVIDER[0], IL_START, DIVIDER[1], RY1)
    # the circuit: islands, the boards that close the hairpins, the start pen
    isl1 = (IC_X[0] + IC_W, IC_START - 64, IC_X[1], IC_TOP)
    isl2 = (IC_X[1] + IC_W, IC_BOTTOM, IC_X[2], RY1)
    board(*isl1)
    board(*isl2)
    board(IC_X[0], IC_TOP + IC_BEND, IC_X[1] + IC_W, IC_TOP + IC_BEND + 32)
    board(IC_X[1], IC_BOTTOM - IC_BEND - 32, RX1, IC_BOTTOM - IC_BEND)
    rpen(m, ic_cx(0), IC_START, 90, IC_W // 2, TRACK_BACK)
    half = IC_W // 2
    bend1 = IC_TOP + IC_BEND // 2
    bend2 = IC_BOTTOM - IC_BEND // 2
    gates = [gate(ic_cx(0), IC_TOP, 90, half),                              # lane 1, its top
             gate((isl1[0] + isl1[2]) // 2, bend1, 0, IC_BEND // 2),        # the first hairpin
             gate(ic_cx(1), IC_TOP, 270, half),                             # lane 2, its top
             gate(ic_cx(1), IC_BOTTOM, 270, half),                          # lane 2, its bottom
             gate((isl2[0] + isl2[2]) // 2, bend2, 0, IC_BEND // 2),        # the second hairpin
             gate(ic_cx(2), IC_BOTTOM, 90, half)]                           # lane 3, its bottom
    return {
        "iceline": {"start": pt(IL_CX, IL_START, yaw=90), "mark": pt(IL_CX, IL_FINISH, yaw=90),
                    "width": (IL_X1 - IL_X0) // 2 - 16, "back": TRACK_BACK},
        "icecircuit": {"start": pt(ic_cx(0), IC_START, yaw=90), "mark": pt(ic_cx(2), IC_TOP, yaw=90),
                       "width": half - 16, "back": TRACK_BACK, "gates": gates},
    }


def plan(rect, text):
    rect(RINK, "#eef8fb", None, "#2a4f9f")
    rect((IL_X0, IL_START, IL_X1, IL_FINISH), "#cfe9f2")
    rect((DIVIDER[0], IL_START, DIVIDER[1], RY1), "#2a4f9f")
    rect((IC_X[0] + IC_W, IC_START - 64, IC_X[1], IC_TOP), "#2a4f9f")
    rect((IC_X[1] + IC_W, IC_BOTTOM, IC_X[2], RY1), "#2a4f9f")
    rect((RX0, RY0, DIVIDER[0], IL_START), "#bdb8ae")
    rect((IC_X[0], RY0, IC_X[0] + IC_W, IC_START), "#bdb8ae")
    text(IL_CX, IL_FINISH + 300, "100 m")
    text(ic_cx(1), IC_TOP + 900, "Circuito")
    text((x0 + x1) / 2, y1 - 400, "Pista de hielo (O-29)")
