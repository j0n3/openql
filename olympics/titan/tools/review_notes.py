"""Review notes per delivered shot id: which take (suffix), extra moments (take seconds), flaws. Read by
mkinventory.py. Written after looking at every contact sheet (and proxies where needed)."""

GHOSTS = "the race gametype draws every player but the followed one as a translucent 'ghost' (mode look, not a capture fault)"
PARTICLES = "preset ultra's ambient particles show as floating specks / soft out-of-focus discs near the camera"
ZNEAR = ("r_znear 48 (near clip plane 1.5 m) hides the start flag the bot stands inside (and, in 01, the other bots "
         "occupying the same spot); side effect: no gun model in this POV")

NOTES = {
    # 00 opening
    "00a": {"suffix": "v3", "moments": [{"t": 6.5, "what": "climbing over the slide-lap wall and the facade"},
                                       {"t": 10.0, "what": "bowl revealed"}], "flaws": [PARTICLES], "poster": 12.0},
    "00b": {"suffix": "v2", "flaws": ["the white roof canopy fills the lower third (the orbit is limited by the sky lid at z 4096 and the hull)"]},
    "00c": {"suffix": "v2", "moments": [{"t": 0.0, "what": "heat 2 under way (GO at -0.7 s), 6 bots in lanes 1-4"}],
            "flaws": [GHOSTS]},
    # 01 round
    "01a": {"suffix": "zn", "flaws": [ZNEAR, "mode HUD: the long rules text of the intro banner overlaps the top phase box "
                                      "('Long jump - intro (CPM)' is hidden under it)"]},
    "01b": {"suffix": "zn", "flaws": [ZNEAR]},
    "01c": {"suffix": "zn", "moments": [{"t": 0.0, "what": "TAB board (3 bots, 6.24 m each) held for the whole take"}],
            "flaws": [ZNEAR, "the bots behind the board keep running and jumping"]},
    "01d": {"suffix": "zn", "moments": [{"t": 0.0, "what": "podium banner '1st Sarge 6.24 m / 2nd Slash / 3rd Keel' (visible 0-2.6 s), PODIUM countdown"}],
            "flaws": [ZNEAR, "the results banner fades after ~2.6 s; the rest is the runway view with the PODIUM countdown"]},
    # 02 track
    "02a": {"moments": [{"t": 0.3, "what": "crosses the start line"}], "flaws": []},
    "02b": {"moments": [{"t": 1.2, "what": "first hurdle"}],
            "flaws": ["after ~5.7 s the bot runs into the camera (follow offset clipped at the lane edge): use 0-5.7 s"]},
    "02c": {"moments": [{"t": 0.7, "what": "GO (heat 1)"}, {"t": 10.9, "what": "the six cross the finish together (10.174 s)"}],
            "flaws": [GHOSTS, "the bots run in perfect sync (same skill, same pilot)"]},
    "02d": {"suffix": "v2", "flaws": []},
    "02e": {"moments": [{"t": 3.6, "what": "next runner leaves the box as the previous one finishes (handover ~23.1 demo)"}],
            "flaws": [GHOSTS, "the white start flag hides part of the waiting runners"]},
    "02f": {"flaws": ["no athletes in this wide"]},
    # 03 infield
    "03a": {"moments": [{"t": 1.9, "what": "take-off at the board"}, {"t": 2.45, "what": "lands in the pit, 5.99 m"},
                        {"t": 2.8, "what": "red landing flag up"}, {"t": 7.5, "what": "second attempt reaches the board"}], "flaws": [PARTICLES]},
    "03b": {"suffix": "v2", "moments": [{"t": 3.6, "what": "first landing (56.09 m)"}, {"t": 9.1, "what": "second landing"}]},
    "03c": {"flaws": ["strafe has no station or venue: it is played from the lobby spawns, so this is the lobby (spawns, "
                      "umbrellas, the coloured park pads) and the west infield"]},
    "03d": {"flaws": ["low and flat: the lane reads as a red strip; no bot (strafejump has no bot pilot)"]},
    "03e": {"flaws": ["first ~0.5 s dark while auto exposure settles: trim it"]},
    # 04 basement
    "04a": {"flaws": ["the dolly reaches the lane's east wall at ~9.5 s: use 0-9.5 s", "no bot (platforms has no bot pilot)"]},
    "04a2": {"flaws": ["the dolly reaches the lane's east wall at ~9.5 s: use 0-9.5 s", "black platforms read dark on lava"]},
    "04b": {"suffix": "v2", "moments": [{"t": 4.8, "what": "announcer 'The platform is shrinking!' (outer ring starts sinking)"}],
            "flaws": ["no bot fell: all six survived the 90 s round (they stand still on the centre)"]},
    # 05 park
    "05a": {"flaws": []},
    # 06 jumps
    "06a": {"moments": [{"t": 1.5, "what": "jump"}, {"t": 2.3, "what": "landing 6.25 m, red flag"}, {"t": 6.3, "what": "second landing"}]},
    "06b": {"moments": [{"t": 3.4, "what": "up the ramp and off the edge"}, {"t": 5.3, "what": "landing 12.66 m"}],
            "flaws": ["after ~4.6 s the ramp's side wall blocks the view: use 0-4.6 s"]},
    "06c": {"moments": [{"t": 9.5, "what": "lands on the target, 10 points"}]},
    "06d": {"moments": [{"t": 10.2, "what": "reaches the bottom platform, 8 levels"}]},
    # 07 circuit
    "07a": {"flaws": ["the bot is small from this height"]},
    "07b": {},
    "07c": {"flaws": ["no bot (obstacles has no bot pilot)"]},
    "07d": {"flaws": ["the six bots run as one overlapping group (same pilot); camera gets too close after ~5.6 s: use 0-5.6 s",
                      "gauntlet sparks where the bots overlap"]},
    # 08 rink
    "08a": {"flaws": ["first ~1.2 s the camera is behind the lane wall: trim it"]},
    "08b": {"suffix": "v3", "flaws": ["venue only: the icecircuit bot never finished a lap (server results: 0 players with a mark)"]},
    "08c": {},
    # 09 tower
    "09a": {"suffix": "v2", "moments": [{"t": 2.5, "what": "landing 12.08 m"}, {"t": 6.6, "what": "landing 12.73 m"}]},
    "09b": {"flaws": ["finishes with a close-up of the bot on top"]},
    "09c": {"moments": [{"t": 5.3, "what": "crosses the finish line (26.13 m/s)"}],
            "flaws": ["after ~5.6 s the bot leaves the tunnel and the chase loses it: use 0-5.6 s"]},
    "09d": {"flaws": ["venue only (no bot pilot); the 48 m wall fills the frame"]},
    "09e": {"flaws": ["venue only (no bot pilot)"]},
    "09f": {"flaws": ["venue only (no bot pilot)"]},
    "09g": {"flaws": ["venue only (no bot pilot)"]},
    "09h": {"flaws": ["venue only (no bot pilot)"]},
    "09i": {"flaws": ["venue only (no bot pilot)"]},
    "09j": {},
    # 10 aim
    "10a": {"suffix": "zn", "moments": [{"t": 0.0, "what": "GO banner tail; first target ~0.9 s"},
                                       {"t": 13.85, "what": "result 13.875 s on screen"}], "flaws": [ZNEAR, PARTICLES]},
    "10b": {"moments": [{"t": 10.9, "what": "result 96.5 % (193 of 200 cells)"}], "flaws": [ZNEAR, PARTICLES,
            "the LG beam starts at the (hidden) gun: what reads is the hit sparks on the target"]},
    "10c": {"moments": [{"t": 18.0, "what": "result 200 m (every target)"}],
            "flaws": [ZNEAR, "the far targets are tiny at 2560x1440 (true to the event)"]},
    "10d": {"moments": [{"t": 2.0, "what": "glass case passes close on the left"},
                        {"t": 6.0, "what": "looks back/sideways at the targets it passed (approximate, ~6-8 s)"},
                        {"t": 13.0, "what": "glass case with its target"}, {"t": 19.5, "what": "result 32.029 s (4 left, +12 s)"}],
            "flaws": ["the turn-round moments are approximate (located on 1 fps frames)"]},
    "10e": {"flaws": ["after ~5.7 s the chase swings over the bot as it turns: use 0-5.7 s"]},
    "10f": {"flaws": [ZNEAR, PARTICLES]},
    "10g": {"flaws": ["the two houses read as the dark walls at left; plates are small"]},
    "10h": {"moments": [{"t": 7.1, "what": "rocket bursts on the flying target (a hit)"}],
            "flaws": ["the shooter is small at the bottom edge"]},
    "10i": {"suffix": "v2", "flaws": ["venue only (rocketmove: bots stand still)"]},
    "10j": {},
    # 11-14
    "11a": {},
    "11b": {"suffix": "v3", "flaws": ["the map edge (grass cut by the sky wall) shows on the right", "a floodlight tower crosses the frame at ~7-9 s"]},
    "12a": {"suffix": "v2", "moments": [{"t": 2.4, "what": "plasma climb up the striped 4 m step face"}],
            "flaws": ["the bot runs backwards (it fires at its feet to push itself), as its pilot does"]},
    "12b": {},
    "12c": {"flaws": ["the bot is small when it BFG-jumps away from the chase"]},
    "13a": {"suffix": "zn", "flaws": [ZNEAR, "mode HUD: the rules text covers the 'Pentathlon 1/5: Long jump' phase box; "
                                      "use 13a2 for a legible title"]},
    "13a2": {"moments": [{"t": 0.0, "what": "TAB board titled 'Pentathlon 1/5: Long jump' with the per-leg points columns"}],
             "flaws": [ZNEAR]},
    "14a": {"suffix": "v2"},
}

NOT_DELIVERED = {
    "01e": "not filmed: the oly_event listing is printed by the local server's console, and video capture only runs during "
           "demo playback (no server, so the command does not exist there); faking it with echo was ruled out",
    "08b with a bot": "the icecircuit bot pilot never completes a lap in d99743d9 (results: 0 players); 08b is a venue shot",
    "icefall elimination": "no bot fell in the 90 s round (rings sank three times); 04b shows the platform and the sinking",
}
