# O-51 reshoot shot list (exec'd by o51.py). Demo seconds of oly-<event>-o51x (home-o51/baseq3/demos);
# times come from o51scout.py (demoparse of the followed bot) and the demo sidecars. GO = 12.3 in every solo demo.

# 03 infield
shot("03c", "03-infield", "strafe", 12.6, 19.4,
     ["dc follow 12.5 20 pov 240,-220,80 240,-40,50 58 smooth"],
     notes="strafe: Sarge's first competition attempt from standing at the lobby spawn (-3648,-1024), strafe hops "
           "north along the west infield, 0 -> ~735 u/s in 5 s (mark 23.99 m/s at 18.03); side tracking from the east")
shot("03d", "03-infield", "strafejump", 12.6, 20.8,
     ["dc follow 12.5 21 pov -200,-300,90 120,-300,60 60 smooth"],
     notes="strafejump: competition attempt 1 from the flag (12.9) down the 124 m lane, through the gate at ~19.45 "
           "(24.739 m/s, ghost saved 19.50); side tracking from the south")
shot("03e", "03-infield", "rjhigh", 15.8, 21.6,
     ["dc fixed 15 22 -3150 -700 40 55", "dc look 15 22 pov"],
     notes="rjhigh: Sarge at the lobby spawn (-3650,-640) rocket-jumps straight up from standing, ~310 u (9.7 m) "
           "each jump (launches 16.25, 18.6; best 9.76 m); fixed low camera east of him tilting up with him")

# 04 basement
shot("04a", "04-basement", "platforms", 12.55, 22.6,
     ["dc move 12 19.68 -3400,-2384,-470 700,-2384,-470 68 linear", "dc look 12 19.68 pov",
      "dc move 19.68 23 -3150,-2128,-440 -1500,-2128,-470 68 linear", "dc look 19.68 23 pov"],
     notes="platforms: Sarge clears the white lane (10 platforms, 12.5-19.6), respawns on the yellow lane at 19.68 "
           "(camera cut there) and starts it; 53 platforms in the round. Dolly down each lane behind him")

# 07 circuit
shot("07c", "07-circuit", "obstacles", 12.8, 24.0,
     ["dc follow 12.5 24.5 pov 360,-140,150 360,-40,110 60 smooth"],
     notes="obstacles: GO 12.3, start 13.0, steps 13.3-15.0, gaps 15.8-18.2, beam 18.5-22.2, into the tunnel 22.3 "
           "(crouched); finish 30.0 (16.927 s); side tracking from the east")

# 08 rink
shot("08b", "08-rink", "icecircuit", 18.6, 27.0,
     ["dc fixed 18 27.5 6480 10200 640 62", "dc look 18 27.5 pov"],
     notes="icecircuit: Sarge up the first lane and round the north hairpin (gates 6144,9600 / 6480,9824 / "
           "6816,9600) 19.5-25.5, down the middle lane; lap 26.238 s (ghost saved 39.28); high fixed camera north "
           "of the hairpin panning with him")

# 09 tower
shot("09d", "09-tower", "rjdouble", 13.4, 21.0,
     ["dc fixed 13 21.5 -3620 9900 100 58", "dc look 13 21.5 pov"],
     notes="rjdouble: two attempts at the 48 m wall: rocket down at 14.0, second rocket at the wall 14.8, apex "
           "~13 m (mark 12.82 m at 16.40); again 18.0/18.8 (13.86 m at 20.47); fixed camera south-west, tilting")
shot("09e", "09-tower", "pcheight", 13.2, 20.0,
     ["dc follow 13 20.5 pov 0,-800,60 0,-1150,-500 62 smooth"],
     notes="pcheight: plasma climb from 14.0 up the 64 m wall, over the top at 18.3, apex 73 m at 19.0 "
           "(mark 73.107 m at 19.08); crane up with him from the south")
shot("09f", "09-tower", "pctime", 12.8, 19.0,
     ["dc fixed 12.5 19.5 -3850 10250 160 60", "dc look 12.5 19.5 pov"],
     notes="pctime: plasma climb 14.2-16.3 up the 24 m wall, stands on top at 17.5 (3.728 s); fixed camera "
           "south-east, tilting up with him")
shot("09h", "09-tower", "gjplatform", 13.0, 23.3,
     ["dc fixed 12.5 23.5 -2620 12250 200 60", "dc look 12.5 23.5 pov"],
     notes="gjplatform: grenade at the foot of the 8 m platform, jump 16.7, on it 18.0; second grenade jump 21.0 "
           "onto the 16 m platform 22.5 (8.696 s, ghost saved 22.33); fixed camera south-east, tilting")
shot("09i", "09-tower", "rpcombo", 12.6, 21.4,
     ["dc follow 12.5 21.5 pov 0,-560,240 0,-640,120 66 smooth"],
     notes="rpcombo: run from 12.9, rocket jump 15.1 over the striped strip (lands 16.5), rocket at the wall's foot "
           "17.4, plasma climb to the top of the 20 m wall 20.0, on top 20.75 (7.482 s, ghost saved 20.52); "
           "follow from behind and above")

# 10 aim
shot("10i", "10-aim", "rocketmove", 14.2, 24.4,
     ["dc move 14 24.5 -5630,9560,150 -5660,9720,130 50 smooth", "dc look 14 24.5 -5730,10800,24"],
     notes="rocketmove: 10 rockets 14.9-22.1 at the rolling ball (32 m), mark 59.997 points at 23.76; behind and "
           "beside the shooter, looking down the field")

# 04 basement: icefall (6 bots, skill 5; plans/p6-o51-icefall.json)
shot("04b", "04-basement", "icefall", 7.0, 17.0,
     ["dc follow 6.5 15.0 pov -260,-380,140 62", "dc fixed 15.0 17.5 -147 -610 -305 62", "dc look 15.0 17.5 pov"],
     notes="icefall: GO 'last one standing' at 10.31; the six push with gauntlets (the five not followed draw as "
           "race ghosts); out: Doom 13.32, Anarki 13.62, Grunt 14.32, Keel 14.87, Sarge (followed, opaque) slides "
           "off the east rim at 15.0 into the lava; Slash wins (5.1 s). Follow Sarge, then hold and tilt down on his fall")

# retakes (takes are never overwritten): first takes o51 kept on disk, these are the delivered ones
for _sid in ("03e", "04a", "04b", "10i"):
    SHOTS[_sid]["suffix"] = "o51b"
for _sid in ("04a", "04b"):   # third takes: 04a dolly lags behind, 04b from the 3-2-1
    SHOTS[_sid]["suffix"] = "o51c"
