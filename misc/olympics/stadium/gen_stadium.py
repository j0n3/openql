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

The venues are modules of their own (venues/): the bowl and its track, the
infield, the basement. This script builds them in order, writes the .map,
the station file (olympics/maps/oly_stadium.json), the shaders and a plan.
"""
import json
import math
import os
import sys

from venues.kit import *
from venues.bowl import *
from venues.infield import *
from venues.basement import *
from venues.shaders import SHADERS, IMAGES, TARGET_IMAGE, write_target_tga
from venues import textures
from venues import bowl, infield, basement, park
from venues import range as v_range, tower, jumps, circuit, rink, slide, tunnel
from venues import bfgtube  # O-58
from venues import bobsleigh  # O-57
from venues import halfpipe
from venues import stack  # O-56

# the map's bounds with the Olympic park (O-28)
HX0, HY0, HX1, HY1 = park.HULL
HULL = park.HULL
# the park's plots, one module each (venues/*.py), built after the stadium
PLOT_VENUES = [v_range, tower, jumps, circuit, rink]
PLOT_VENUES.append(bfgtube)  # O-58: the second row's column 4
PLOT_VENUES.append(stack)  # O-56: second row, column 1

# the order the stations are written in (the rest follow)
STATION_ORDER = ["longjump", "padjump", "hurdles", "strafejump", "timetrial", "platforms", "icefall"]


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
    series, plats = basement.build_basement(m, HULL)
    infield.build_paving(m)
    bowl.build_oval(m)
    bowl.build_hurdles(m)
    for back, (y0, y1) in infield.PENS + [bowl.TRACK_PEN]:
        pen(m, back, y0, y1)
    infield.build_jumppad(m)
    infield.build_rj_scale(m)
    infield.build_sunshades(m)
    bowl.build_floodlights(m)
    infield.build_spawns(m)
    bowl.build_intermission(m)

    # the Olympic park (O-28): the walk, the plots, the teleporters, each venue
    park.build(m)
    plot_stations = {}
    for v in PLOT_VENUES:
        plot_stations.update(v.build(m))
    print(bfgtube.validate())  # O-58: the tube's own checks (asserts)
    # O-44: the slide lap round the outside of the stadium
    plot_stations.update(slide.build(m))
    # O-45: the weapon tunnel under it
    plot_stations.update(tunnel.build(m))
    # O-57: the bobsleigh chute on the park's second row
    plot_stations.update(bobsleigh.build(m))
    # O-55: the skate halfpipe, second row of the park
    plot_stations.update(halfpipe.build(m))

    # O-41: q3map2 chops the world into 1024 unit blocks on x, y and z by
    # default. Over this open map (510 x 645 m, 150 m high) that alone made
    # some 2000 clusters, most of them empty sky, and vis took 4 minutes.
    # Chop on x and y only: the columns still group brushes for collision and
    # culling, and vis takes about a second.
    m.write(os.path.join(outdir, "oly_stadium.map"),
            {"message": "Olympics Stadium (prototype)", "_ambient": "24", "_lightmapscale": "2",
             "gridsize": "256 256 256", "_blocksize": "1024 1024 0"})

    found = {}
    for st in (infield.stations(), bowl.stations(), basement.stations(series), plot_stations):
        found.update(st)
    order = STATION_ORDER + sorted(k for k in found if k not in STATION_ORDER)
    stations = {"stations": {k: found[k] for k in order if k in found}}
    os.makedirs(os.path.join(outdir, "olympics", "maps"), exist_ok=True)
    with open(os.path.join(outdir, "olympics", "maps", "oly_stadium.json"), "w") as f:
        json.dump(stations, f, indent=2)
    os.makedirs(os.path.join(outdir, "scripts"), exist_ok=True)
    with open(os.path.join(outdir, "scripts", "oly_stadium.shader"), "w") as f:
        f.write(SHADERS)
    os.makedirs(os.path.join(outdir, "textures", "oly"), exist_ok=True)
    for name, draw in IMAGES.items():  # R-06: the surfaces' images (venues/textures.py)
        textures.write(os.path.join(outdir, "textures", "oly", name + ".tga"), draw())
    write_target_tga(os.path.join(outdir, "textures", "oly", TARGET_IMAGE + ".tga"))

    write_plan(os.path.join(outdir, "oly_stadium_plan.svg"), plats)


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

    slide.plan_ring(lambda pts, fill: poly(pts, *G, fill))  # O-44, under the stadium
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
    for back, (y0, y1) in PENS + [TRACK_PEN]:  # the start pens (O-24)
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

    # the Olympic park (O-28): plots, walk, teleporter pads
    def prect(r, fill, label=None, stroke="none"):
        rect(r, *G, fill, label, stroke)

    def ptext(x, y, t):
        text(x, y, *G, t)

    park.plan(prect, ptext)
    for v in PLOT_VENUES + [slide, tunnel]:
        v.plan(prect, ptext)
    bobsleigh.plan(prect, ptext)  # O-57
    ptext(-3776, -700, "Teletransportes")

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
             "Muros exteriores y techo: cielo", "",
             "Parque olímpico al norte: una parcela", "por familia, teletransportes en el", "vestíbulo (y de vuelta en cada parcela)", "", "Rampa del vestíbulo baja al sótano",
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

