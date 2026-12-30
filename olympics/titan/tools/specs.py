"""Shot list of the Olympics film (Titan camera unit). batch.py writes shots/<chapter>/<id>.json from this.

Each shot: chapter, event, demo (under olympics/home/baseq3/demos), start/end (demo seconds), look (clean|hud),
camera (dc lines), cvars (on top of BASE[look]), timed ([take second, console command]), notes.
Coordinates: game units (32 u = 1 m); stations from oly_stadium.pk3 olympics/maps/oly_stadium.json.
"""

# per-look extra cvars on top of tools/looks/oly-ultra-<look>.json
BASE = {
    "clean": {"cg_draw2D": "0", "cg_drawGun": "0", "cg_railTrailTime": "1500"},
    # HUD/POV: the gun model only where the weapon matters (aim events) - set per shot
    "hud": {"cg_draw2D": "1", "cg_drawGun": "0", "cg_gauntletFx": "0", "cg_railTrailTime": "1500"},
}
GUN = {"cg_drawGun": "1"}
# the shooting posts: the start flag stands where the shooter stands; a 48 u near plane hides it (targets are 16 m+ away)
ZN = {"cg_drawGun": "0", "r_znear": "48"}

SHOTS = {}


def shot(sid, chapter, demo, start, end, look="clean", camera=(), event=None, notes="", **k):
    d = dict(chapter=chapter, demo=demo, start=start, end=end, look=look, camera=list(camera), event=event,
             notes=notes)
    d.update(k)
    SHOTS[sid] = d


# ---------------------------------------------------------------- 01 how a round works (HUD, follow Sarge, 4 bots)
LJ = "oly-longjump-hud"   # intro 0.35, practice 9.33, 3-2-1 18.3/19.3/20.3, GO 21.33, TAB 33.3-40.3 (recorded), podium 42.0
shot("01a", "01-round", LJ, 1.2, 7.6, "hud", event="longjump", cvars=ZN,
     notes="intro banner: event name, rules, record; HUD of a player (following Sarge)")
shot("01b", "01-round", LJ, 12.0, 24.0, "hud", event="longjump", cvars=ZN,
     notes="practice box with the phase countdown, then the 3-2-1 and GO with the announcer")
shot("01c", "01-round", LJ, 33.6, 39.6, "hud", event="longjump", timed=[[0.0, "+scores"]], cvars=ZN,
     notes="TAB scoreboard during the competition (the recording client held TAB 33.3-40.3)")
shot("01d", "01-round", LJ, 42.2, 49.2, "hud", event="longjump", cvars=ZN, notes="podium/results screen")

# ---------------------------------------------------------------- 10 aim range (POV = the bot's own view)
shot("10a", "10-aim", "oly-flickrail-b", 14.6, 28.8, "hud", event="flickrail", cvars=ZN,
     notes="flick rail POV: 10 targets round the bay, mark 13.875 s at 28.46")
shot("10b", "10-aim", "oly-lgtrack-b", 13.6, 25.0, "hud", event="lgtrack", cvars=ZN,
     notes="LG tracking POV: beam on the moving target, mark 96.5 % at 24.55")
shot("10c", "10-aim", "oly-raildist-b", 13.4, 31.8, "hud", event="raildist", cvars=ZN,
     notes="long range rail POV: 24 m to 200 m, mark 200 m (all 12) at 31.42")
shot("10d", "10-aim", "oly-runrail-b", 13.6, 33.6, "hud", event="runrail", cvars=GUN,
     notes="run and rail POV, 200 m lane, glass cases shot from behind; mark 32.029 s at 33.08")
shot("10e", "10-aim", "oly-runrail-b", 14.0, 24.0, "clean", event="runrail",
     camera=["dc chase 13 34 pov 150 60 40 75 4"], notes="run and rail third person, chase")
shot("10f", "10-aim", "oly-skeet-b", 14.3, 25.3, "hud", event="skeet", cvars=ZN,
     notes="skeet POV, 20/20 (mark at 63.42)")
shot("10g", "10-aim", "oly-skeet-b", 30.0, 37.0, "clean", event="skeet",
     camera=["dc fixed 29 38 -5728 11420 230 82 6,90,0"], notes="skeet wide behind the shooter, two houses")
shot("10h", "10-aim", "oly-flyingtarget-b", 20.0, 30.0, "clean", event="flyingtarget",
     camera=["dc fixed 19 31 -5900 12560 140 85 -14,82,0"], notes="flying target wide, rockets at it; 17 hits")
shot("10i", "10-aim", "oly-skeet-b", 40.0, 46.0, "clean", event="rocketmove",
     camera=["dc move 39 47 -6300,9000,760 -5200,9100,800 70 smooth", "dc look 39 47 -5728,10800,0"],
     notes="rocketmove venue (no bot pilot: venue only)")
shot("10j", "10-aim", "oly-skeet-b", 47.0, 54.0, "clean", event=None,
     camera=["dc move 46 55 -6464,5900,3000 -6464,8600,3500 75 smooth 42,90,0"], notes="range aerial")

# ---------------------------------------------------------------- 03 infield jumps / 06 jumps plot / 09 tower
shot("06a", "06-jumps", "oly-circlejump-a", 11.6, 17.8, event="circlejump",
     camera=["dc fixed 11 19 -40 7480 60 55", "dc look 11 19 pov"],
     notes="circle jump from the side; landings (6.25 m) at 13.92 and 17.87 demo")
shot("06b", "06-jumps", "oly-rampjump-a", 13.0, 21.0, event="rampjump",
     camera=["dc fixed 12 22 -420 8380 330 62", "dc look 12 22 pov"],
     notes="ramp jump side view, landing 12.66 m at 18.27 demo")
shot("06c", "06-jumps", "oly-trampoline-a", 12.4, 22.8, event="trampoline",
     camera=["dc follow 12 23 pov 520,-260,200 68"], notes="trampoline pad to pad, 10 points at 21.92 demo")
shot("06d", "06-jumps", "oly-drop-a", 13.0, 23.6, event="drop",
     camera=["dc follow 12.5 24 pov -560,-420,120 68"], notes="drop tower, crane down with the bot, 8 levels at 23.17")
shot("09a", "09-tower", "oly-rjlong-a", 12.6, 20.6, event="rjlong",
     camera=["dc fixed 12 21 -2700 8150 380 56", "dc look 12 21 pov"],
     notes="rocket long jump side view; landings 12.08 m at 15.11 and 12.73 m at 19.20 demo")
shot("09b", "09-tower", "oly-pcledges-a", 13.0, 24.0, event="pcledges",
     camera=["dc follow 12.5 25 pov 0,-640,40 70"], notes="plasma climb up the ledges, crane up")
shot("09c", "09-tower", "oly-rjtunnel-a", 12.6, 20.6, event="rjtunnel",
     camera=["dc chase 12 21 pov 230 70 0 78 5"], notes="rocket tunnel, finish 26.13 m/s at 17.91 demo")
V = "oly-rjlong-a"   # venue shots: Sarge stands at the rocket long jump flag
shot("09d", "09-tower", V, 2.5, 8.5, event="rjdouble",
     camera=["dc move 2 9 -4050,9500,180 -3600,9450,260 68 smooth", "dc look 2 9 -3232,10420,760"],
     notes="venue: rjdouble 48 m wall (no bot pilot)")
shot("09e", "09-tower", V, 2.5, 8.5, event="pcheight",
     camera=["dc key 2 -3232 10700 90 8 90 0 70", "dc key 9 -3232 10700 90 -58 90 0 70"],
     notes="venue: pcheight 64 m wall, tilt up (no bot pilot)")
shot("09f", "09-tower", V, 2.5, 8.5, event="pctime",
     camera=["dc move 2 9 -4700,10250,200 -3800,10250,200 68 smooth", "dc look 2 9 -4192,10930,420"],
     notes="venue: pctime 24 m wall (no bot pilot)")
shot("09g", "09-tower", V, 2.5, 8.5, event="gjlong",
     camera=["dc move 2 9 -4800,7300,600 -4800,8900,700 68 smooth", "dc look 2 9 -4192,8500,0"],
     notes="venue: grenade long jump field (no bot pilot)")
shot("09h", "09-tower", V, 2.5, 8.5, event="gjplatform",
     camera=["dc move 2 9 -2650,11750,260 -2600,12300,460 68 smooth", "dc look 2 9 -3232,12850,330"],
     notes="venue: grenade platforms 8 m and 16 m (no bot pilot)")
shot("09i", "09-tower", V, 2.5, 8.5, event="rpcombo",
     camera=["dc move 2 9 -2432,7350,520 -2432,8650,700 68 smooth 22,90,0"],
     notes="venue: rocket+plasma corridor, striped strip and 20 m wall (no bot pilot)")
shot("09j", "09-tower", V, 2.5, 8.5, event=None,
     camera=["dc move 2 9 -6200,6300,2500 -5000,6600,3200 75 smooth", "dc look 2 9 -3232,10000,500"],
     notes="wide of the tower and rocket field plot")

# ---------------------------------------------------------------- 07 circuit / 08 rink
shot("07a", "07-circuit", "oly-bhopcurve-a", 13.4, 23.4, event="bhopcurve",
     camera=["dc follow 13 34 pov 0,-260,900 72"], notes="bunny hop curve from high above (bot ~20.6 s)")
shot("07b", "07-circuit", "oly-slalom-a", 14.5, 22.5, event="slalom",
     camera=["dc follow 14 24 pov 330,-90,40 68"], notes="slalom side tracking (bot ~16.7 s)")
shot("07c", "07-circuit", "oly-slalom-a", 40.0, 46.0, event="obstacles",
     camera=["dc move 39 47 4900,7700,320 4900,10300,360 68 smooth", "dc look 39 47 4352,9200,140"],
     notes="venue: obstacles deck over the sand pit (no bot pilot)")
shot("08a", "08-rink", "oly-iceline-a", 12.8, 21.4, event="iceline",
     camera=["dc follow 12.5 22 pov 420,40,70 68"], notes="100 m on ice, side tracking (bot ~9.8 s)")
shot("08b", "08-rink", "oly-iceline-a", 30.0, 38.0, event="icecircuit",
     camera=["dc move 29 39 5900,8600,1700 7600,8800,1800 66 smooth", "dc look 29 39 6800,9800,0"],
     notes="venue: the ice circuit's north hairpin round island 1 (the bot pilot did not finish a lap in this build: no take with a bot)")
shot("08c", "08-rink", "oly-iceline-a", 40.0, 45.0, event=None,
     camera=["dc move 39 46 5100,5900,2700 7300,6500,3100 75 smooth", "dc look 39 46 6464,9400,0"],
     notes="rink aerial")

# ---------------------------------------------------------------- 11 slide lap / 12 tunnel (rocket/bfg from p2)
shot("12b", "12-tunnel", "oly-tunnelrocket-a", 15.0, 23.0, event="tunnelrocket",
     camera=["dc ride 14 24 pov 200 60 0 82"], notes="rocket tunnel race, ride cam (bot 41.0 s)")
shot("12c", "12-tunnel", "oly-tunnelbfg-a", 15.0, 23.0, event="tunnelbfg",
     camera=["dc chase 14 24 pov 240 80 0 80 5"], notes="BFG tunnel race, chase (bot ~44 s)")

# ---------------------------------------------------------------- 04 basement, 05 park, 00/14 aerials
shot("04a", "04-basement", "oly-iceline-a", 2.0, 14.0, event="platforms",
     camera=["dc move 1.5 14.5 -2900,-2384,-420 3300,-2384,-380 72 smooth 12,0,0"],
     notes="platforms, the white lane over lava (no bot pilot)")
shot("04a2", "04-basement", "oly-iceline-a", 14.0, 26.0, event="platforms",
     camera=["dc move 13 27 -2900,2352,-420 3300,2352,-380 72 smooth 12,0,0"],
     notes="platforms, the black lane over lava (no bot pilot)")
shot("05a", "05-park", "oly-iceline-a", 26.0, 40.0, event=None,
     camera=["dc move 25 41 -6500,5600,3600 6500,5600,3600 75 linear 34,90,0"],
     notes="high aerial truck over the five park plots, west to east")
shot("00b", "00-opening", "oly-iceline-a", 2.0, 14.0, event=None,
     camera=["dc orbit 1.5 14.5 0,500,0 6300 3700 248 292 85"], notes="high wide orbit of the stadium")
shot("00a", "00-opening", "oly-iceline-a", 2.0, 16.0, event=None,
     camera=["dc key 2 -7000 -5850 120 -6 49 0 75", "dc key 5.5 -6350 -5100 800 -2 48 0 75",
             "dc key 8.5 -5700 -4350 1750 10 47 0 75", "dc key 12 -4500 -3000 2050 22 46 0 75",
             "dc key 16 -3300 -1650 2400 32 44 0 75"],
     notes="drone approach low over the grass from the SW corner, rising over the roof to the bowl")
shot("14a", "14-end", "oly-iceline-a", 30.0, 44.0, event=None,
     camera=["dc move 29 45 0,1500,1500 0,9800,3800 70 linear 16,270,0"],
     notes="slow pull back and rise away from the stadium over the park, ending wide")
shot("11b", "11-slide", "oly-iceline-a", 44.0, 54.0, event="slidelap",
     camera=["dc key 44 -2600 -5120 2500 50 0 0 75", "dc key 49 2000 -5120 2600 50 5 0 75",
             "dc key 54 6300 -3500 2700 50 50 0 75"],
     notes="high drone over the slide lap round the south-east of the stadium")
shot("03c", "03-infield", "oly-iceline-a", 2.0, 7.0, event="strafe",
     camera=["dc move 1 8 -4300,-1500,260 -4300,1500,260 68 smooth 10,15,0"],
     notes="strafe has no station: played from the lobby spawns; venue = lobby and infield west")
shot("03d", "03-infield", "oly-iceline-a", 8.0, 14.0, event="strafejump",
     camera=["dc move 7 15 -3100,-420,140 1000,-420,140 66 smooth 6,12,0"],
     notes="strafe jump lane, start to the gate at 124 m (no bot pilot)")
shot("03e", "03-infield", "oly-iceline-a", 15.0, 21.0, event="rjhigh",
     camera=["dc key 15 2300 -1216 80 6 0 0 70", "dc key 21 2300 -1216 80 -55 0 0 70"],
     notes="rocket high jump scale tower, tilt up (no bot pilot)")
shot("02f", "02-track", "oly-iceline-a", 22.0, 27.0, event=None,
     camera=["dc move 21 28 -2200,-3500,720 1800,-3500,720 60 linear 18,90,0"],
     notes="wide of the track lanes on the south straight")

# ---------------------------------------------------------------- 02 track / 03 infield / 11 slide / 12 plasma (p3 "-b" demos)
shot("02a", "02-track", "oly-timetrial-b", 13.0, 21.0, event="timetrial",
     camera=["dc follow 12.5 22 pov 0,-330,30 -90,-330,30 58 linear"], notes="time trial, tracking alongside (10.000 s)")
shot("02b", "02-track", "oly-hurdles-b", 13.0, 21.0, event="hurdles",
     camera=["dc follow 12.5 22 pov 40,330,-16 58"], notes="hurdles, low side tracking over the hurdles (10.000 s)")
shot("02d", "02-track", "oly-run-b", 13.0, 21.0, event="run",
     camera=["dc fixed 12.5 22 2304 300 1300 20", "dc look 12.5 22 pov"], notes="200 m round the east bend, high angle (20.593 s)")
shot("03a", "03-infield", "oly-longjump-b", 14.8, 22.8, event="longjump",
     camera=["dc fixed 14 23 -520 640 70 55", "dc look 14 23 pov"],
     notes="long jump side view, take-off and landing in the pit (5.99 m at 17.24 demo), red landing flag")
shot("03b", "03-infield", "oly-padjump-b", 12.8, 22.8, event="padjump",
     camera=["dc follow 12.5 23 pov -60,-430,70 62"], notes="jump pad launch and long flight (56.09 m at 16.38 and 21.94)")
shot("11a", "11-slide", "oly-slidelap-b", 16.0, 26.0, event="slidelap",
     camera=["dc chase 15 27 pov 260 90 0 82 6"], notes="slide lap chase into the banked east bend (35.941 s)")
shot("12a", "12-tunnel", "oly-tunnelplasma-b", 24.5, 32.5, event="tunnelplasma",
     camera=["dc fixed 24 33 7350 -1850 -1170 60", "dc look 24 33 pov"],
     notes="plasma tunnel race: the bot (running backwards, firing at its feet) climbs the 4 m step at the east bend, 26.9-28.6 demo (51.628 s lap)")

# ---------------------------------------------------------------- group events (p4: 6 bots)
shot("00c", "00-opening", "oly-sprint-a", 23.2, 31.6, event="sprint",
     camera=["dc move 22.5 32.5 -1500,-1940,52 1650,-1940,52 60 linear", "dc look 22.5 32.5 pov@0,-60,-10"],
     notes="low dolly along the track, heat 2 of the sprint (GO 22.51), 6 bots")
shot("02c", "02-track", "oly-sprint-a", 8.6, 19.8, event="sprint",
     camera=["dc fixed 8 21 1760 -2208 64 28 1,180,0"],
     notes="sprint heat 1 from the finish line, telephoto: GO at 9.32 demo, finish ~19.5")
shot("02e", "02-track", "oly-relay-a", 19.5, 27.5, event="relay",
     camera=["dc fixed 19 28 -1330 -1880 120 62", "dc look 19 28 -1610,-2208,40"],
     notes="relay: the start box, the next runner goes when the previous crosses the finish (~23.1 demo)")
shot("07d", "07-circuit", "oly-teamtrial-a", 13.0, 21.0, event="teamtrial",
     camera=["dc follow 12.5 22 pov 0,-420,820 74"], notes="team trial, 2 teams of 3 in the S (20.577 s)")
shot("04b", "04-basement", "oly-icefall-a", 28.0, 38.0, event="icefall",
     camera=["dc move 27 39 -760,-560,-290 -720,-260,-300 58 smooth", "dc look 27 39 -256,0,-440"],
     notes="icefall: 6 bots on the ice platform, the rings sink at 32.83 demo ('The platform is shrinking!')")
shot("13a", "13-pentathlon", "oly-pentathlon-a", 1.0, 6.5, "hud", event="pentathlon", cvars=ZN,
     notes="pentathlon intro banner, leg 1/5")
shot("13a2", "13-pentathlon", "oly-pentathlon-tab", 5.5, 10.5, "hud", event="pentathlon", timed=[[0.0, "+scores"]], cvars=ZN,
     notes="pentathlon intro with the TAB board titled 'Pentathlon 1/5: Long jump' (the recording client held TAB ~4-12 s)")
