#!/usr/bin/env python3
"""make_edl.py - writes olympics-showcase.json (EDL for oly_edit.py) from the shot plan below.

Takes: Titan unit 1 inventory (/home/j0n3/showcase/olympics/inventory.json). Times are take seconds.
v3: the 13 O-51 reshoots (bots doing the events, fork-build a2d51397) replace the venue-only takes; 09g stays a
venue shot (its gjlong pilot never jumps in a2d51397).
Run anywhere: python3 make_edl.py [inventory.json] > ../edit/olympics-showcase.json
"""
import json
import sys

INV = sys.argv[1] if len(sys.argv) > 1 else "/home/j0n3/showcase/olympics/inventory.json"
# v3: the O-51 reshoot added "<id>-o51" entries after the venue-only ones they supersede (superseded_by)
takes = {t["id"]: t for t in json.load(open(INV))["takes"] if not t.get("superseded_by")}
GFX = "/home/j0n3/showcase/olympics/gfx-v2"   # v3: OpenQL brand v2 (comp/olygfx.py at 85901676); v1/v2 used gfx/
# first-person HUD clips: the caption's rule line ran into the health/armour HUD (bottom centre, y>=1216),
# so those captions sit 260 px higher (brand v2: the light plate is about as tall; checked again for v3)
HUD_UP = {"dy": -260}

# (clip name, take id, in, out, game sound?, trans, [overlays], [voice (id, at)], [music cues])
# overlay: (png id, at, dur, extra)
P = [
    # --- cold open
    ("open-drone", "00a", 5.4, 14.0, True, "fade", [], [("00-01", 5.3)], [("swell", 0.0, "film opens: drone low over the grass, rising")]),
    ("open-orbit", "00b", 0.0, 8.0, False, "dissolve", [("title", 0.8, 6.6, {"dim": 0, "slide": "up", "fade_in": 0.6, "fade_out": 0.6})],
     [("00-02", 3.2)], [("hit", 0.8, "title card OLYMPICS")]),
    ("open-sprint", "00c", 0.0, 8.4, True, "dissolve", [], [], [("drop", 0.0, "into the action: sprint heat")]),
    # --- how a round works
    ("round-intro", "01a", 0.0, 6.4, True, "cut", [], [("01-01", 0.6)], [("out", 0.0, "underscore lighter under the HUD explainer")]),
    ("round-practice", "01b", 0.0, 11.0, True, "cut", [], [("01-02", 0.5)], [("hit", 9.29, "announcer GO")]),
    ("round-board", "01c", 0.0, 6.0, True, "cut", [], [("01-03", 0.4)], []),
    ("round-podium", "01d", 0.0, 7.0, True, "cut", [], [("01-04", 0.3)], []),
    # --- 01 the track
    ("track-wide", "02f", 0.0, 5.0, True, "dip", [("zone-track", 0.3, 3.8, {})], [("02-01", 0.6)], [("swell", 0.0, "zone 01 the track")]),
    ("track-timetrial", "02a", 0.0, 6.5, True, "cut", [("cap-timetrial", 0.5, 5.4, {})], [], []),
    ("track-hurdles", "02b", 0.0, 5.6, True, "cut", [("cap-hurdles", 0.4, 4.8, {})], [], []),
    ("track-sprint", "02c", 0.0, 10.8, True, "cut", [("cap-sprint", 1.2, 5.0, {})], [("02-02", 1.4)], [("hit", 0.7, "sprint GO")]),
    ("track-200", "02d", 0.0, 7.0, True, "cut", [("cap-run", 0.4, 5.6, {})], [("02-03", 0.5)], []),
    ("track-relay", "02e", 0.0, 7.5, True, "cut", [("cap-relay", 0.6, 6.0, {})], [], []),
    # --- 02 the infield
    ("infield-longjump", "03a", 0.0, 7.0, True, "dip", [("zone-infield", 0.1, 2.3, {}), ("cap-longjump", 2.6, 4.2, {})],
     [("03-01", 0.3)], [("swell", 0.0, "zone 02 the infield")]),
    ("infield-padjump", "03b", 0.0, 9.4, True, "cut", [("cap-padjump", 0.5, 6.0, {})], [("03-02", 1.2)], []),
    ("infield-strafe", "03c", 0.3, 6.1, True, "cut", [("cap-strafe", 0.3, 5.0, {})], [("03-03", 0.3)], []),
    ("infield-strafejump", "03d", 0.6, 7.3, True, "cut", [("cap-strafejump", 0.3, 5.4, {})], [], []),
    ("infield-rjhigh", "03e", 0.2, 5.7, True, "cut", [("cap-rjhigh", 0.3, 4.9, {})], [], []),
    # --- 03 the basement
    ("base-platforms", "04a", 0.2, 10.0, True, "dip", [("zone-basement", 0.3, 2.9, {}), ("cap-platforms", 3.4, 5.8, {})],
     [("04-01", 0.5)], [("swell", 0.0, "zone 03 the basement, lava light")]),
    ("base-icefall", "04b", 0.0, 9.0, True, "cut", [("cap-icefall", 0.4, 6.0, {})], [("04-02", 0.4)], []),
    # --- 04 the park
    ("park-aerial", "05a", 0.0, 12.0, True, "dip", [("zone-park", 0.5, 4.0, {})], [("05-01", 1.2)], [("swell", 0.0, "zone 04 the Olympic park: big aerial")]),
    # --- 05 jumps
    ("jumps-circle", "06a", 0.0, 6.2, True, "dissolve", [("zone-jumps", 0.1, 2.3, {}), ("cap-circlejump", 2.6, 3.4, {})],
     [("06-01", 0.3)], [("hit", 0.72, "zone 05 jumps (announcer GO)")]),
    ("jumps-ramp", "06b", 0.0, 4.6, True, "cut", [("cap-rampjump", 0.2, 4.2, {})], [], []),
    ("jumps-trampoline", "06c", 0.0, 10.4, True, "cut", [("cap-trampoline", 0.4, 5.0, {})], [], []),
    ("jumps-drop", "06d", 0.0, 10.6, True, "cut", [("cap-drop", 0.4, 5.4, {})], [("06-02", 1.0)], []),
    # --- 06 circuit
    ("circuit-bhop", "07a", 0.0, 8.0, True, "dip", [("zone-circuit", 0.2, 2.4, {}), ("cap-bhopcurve", 2.8, 4.8, {})],
     [("07-01", 0.4)], [("swell", 0.0, "zone 06 the circuit")]),
    ("circuit-slalom", "07b", 0.0, 6.5, True, "cut", [("cap-slalom", 0.3, 5.6, {})], [], []),
    ("circuit-obstacles", "07c", 0.7, 9.2, True, "cut", [("cap-obstacles", 0.3, 6.0, {})], [], []),
    ("circuit-teamtrial", "07d", 0.0, 5.6, True, "cut", [("cap-teamtrial", 0.2, 5.2, {})], [("07-02", 0.2)], []),
    # --- 07 rink
    ("rink-aerial", "08c", 0.0, 5.0, True, "dip", [("zone-rink", 0.3, 3.9, {})], [("08-01", 1.6)], [("swell", 0.0, "zone 07 the ice rink")]),
    ("rink-iceline", "08a", 1.2, 8.6, True, "cut", [("cap-iceline", 0.4, 5.6, {})], [], []),
    ("rink-circuit", "08b", 0.5, 7.3, True, "cut", [("cap-icecircuit", 0.3, 6.0, {})], [], []),
    # --- 08 tower
    ("tower-wide", "09j", 0.0, 3.7, True, "dip", [("zone-tower", 0.2, 3.3, {})], [("09-01", 0.4)], [("swell", 0.0, "zone 08 the tower: weapons")]),
    ("tower-rjlong", "09a", 0.0, 7.5, True, "cut", [("cap-rjlong", 0.3, 6.0, {})], [], []),
    ("tower-rjdouble", "09d", 3.9, 7.6, True, "cut", [("cap-rjdouble", 0.2, 3.3, {})], [], []),
    ("tower-pcheight", "09e", 0.6, 6.3, True, "cut", [("cap-pcheight", 0.3, 4.6, {})], [("09-02", 0.2)], []),
    ("tower-pctime", "09f", 0.7, 4.4, True, "cut", [("cap-pctime", 0.2, 3.3, {})], [], []),
    ("tower-pcledges", "09b", 0.0, 9.0, True, "cut", [("cap-pcledges", 0.4, 5.6, {})], [], []),
    ("tower-gjlong", "09g", 0.0, 3.7, True, "cut", [("cap-gjlong", 0.2, 3.3, {})], [("09-03", 0.2)], []),
    ("tower-gjplatform", "09h", 3.3, 9.8, True, "cut", [("cap-gjplatform", 0.3, 5.2, {})], [], []),
    ("tower-rpcombo", "09i", 0.9, 7.6, True, "cut", [("cap-rpcombo", 0.3, 5.4, {})], [], []),
    ("tower-rjtunnel", "09c", 0.0, 5.6, True, "cut", [("cap-rjtunnel", 0.2, 5.0, {})], [], []),
    # --- 09 range (first person)
    ("range-aerial", "10j", 0.0, 7.0, True, "dip", [("zone-range", 0.3, 3.6, {})], [("10-01", 0.8)], [("swell", 0.0, "zone 09 the range: tension, first person")]),
    ("range-flick", "10a", 0.0, 14.2, True, "cut", [("cap-flickrail", 0.5, 5.5, HUD_UP)], [("10-02", 1.0)], [("hit", 13.85, "flick rail result on screen")]),
    ("range-lg", "10b", 0.0, 11.4, True, "cut", [("cap-lgtrack", 0.5, 5.5, HUD_UP)], [("10-03", 1.2)], []),
    ("range-raildist", "10c", 8.0, 18.4, True, "cut", [("cap-raildist", 0.4, 6.0, HUD_UP)], [("10-04", 0.6)], []),
    ("range-runrail", "10d", 0.0, 14.0, True, "cut", [("cap-runrail", 0.4, 6.0, HUD_UP)], [("10-05", 0.8)], []),
    ("range-runrail3", "10e", 0.0, 5.7, True, "cut", [], [], []),
    ("range-skeet", "10f", 0.0, 7.0, True, "cut", [("cap-skeet", 0.4, 5.0, HUD_UP)], [("10-06", 0.4)], []),
    ("range-skeetwide", "10g", 0.0, 3.5, True, "cut", [], [], []),
    ("range-flying", "10h", 2.0, 10.0, True, "cut", [("cap-flyingtarget", 0.3, 5.0, {})], [], []),
    ("range-rocketmove", "10i", 1.6, 9.6, True, "cut", [("cap-rocketmove", 0.3, 5.4, {})], [], []),
    # --- 10 slide lap
    ("slide-drone", "11b", 0.0, 7.0, True, "dip", [("zone-slide", 0.3, 3.3, {})], [("11-01", 0.6)], [("swell", 0.0, "zone 10 the slide lap: speed")]),
    ("slide-ride", "11a", 0.0, 10.0, True, "cut", [("cap-slidelap", 0.4, 5.6, {})], [("11-02", 1.4)], []),
    # --- 11 tunnel
    ("tunnel-plasma", "12a", 0.0, 8.0, True, "dip", [("zone-tunnel", 0.2, 2.4, {}), ("cap-tunnelplasma", 2.8, 4.8, {})],
     [("12-01", 0.3), ("12-02", 4.4)], [("swell", 0.0, "zone 11 the tunnel: underground")]),
    ("tunnel-rocket", "12b", 0.0, 8.0, True, "cut", [("cap-tunnelrocket", 0.3, 5.6, {})], [], []),
    ("tunnel-bfg", "12c", 0.0, 8.0, True, "cut", [("cap-tunnelbfg", 0.3, 5.6, {})], [], []),
    # --- 12 combined
    ("comb-pent", "13a", 0.0, 5.5, True, "dip", [("zone-combined", 0.2, 3.2, {})], [("13-01", 0.4)], [("swell", 0.0, "zone 12 combined")]),
    ("comb-board", "13a2", 0.0, 5.0, True, "cut", [("cap-pentathlon", 0.2, 4.6, {})], [], []),
    ("comb-finish", "02c", 5.0, 10.8, True, "cut", [], [("13-02", 0.3)], [("swell", 0.0, "build to the ending")]),
    # --- end
    ("end-pullback", "14a", 0.0, 14.0, True, "dissolve",
     [("end", 8.4, 5.6, {"dim": 0, "slide": "up", "fade_in": 0.8, "fade_out": 0.01})],
     [("13-03", 1.0), ("14-01", 6.3), ("14-02", 8.7)], [("hit", 8.4, "end card: and more still coming..."), ("out", 14.0, "film ends (fade)")]),
]

clips, voice, overlays, cues = [], [], [], []
total = 0.0
for name, tid, a, b, game, trans, ovs, vos, mc in P:
    t = takes[tid]
    assert 0 <= a < b <= t["duration_s"] + 1e-6, (name, a, b, t["duration_s"])
    c = {"name": name, "src": t["path"], "in": a, "out": b, "take": tid}
    if game:
        c["game"] = True
    if trans != "cut":
        c["trans"] = {"type": trans, "dur": {"dissolve": 0.5, "dip": 0.6, "fade": 0.8}[trans]}
    clips.append(c)
    for oid, at, dur, extra in ovs:
        overlays.append({"type": "png", "src": f"{GFX}/{oid}.png", "clip": name, "at": at, "dur": dur, **extra})
    for vid, at in vos:
        voice.append({"id": vid, "clip": name, "at": at})
    for kind, at, note in mc:
        cues.append({"kind": kind, "clip": name, "at": at, "note": note})
    total += b - a

edl = {
    "id": "olympics-showcase",
    "note": "OpenQL Olympics showcase v3, picture lock candidate. No music: music_cues mark where it goes. Build fork-build "
            "d99743d9; the 13 O-51 reshoots (03c 03d 03e 04a 04b 07c 08b 09d 09e 09f 09h 09i 10i) from a2d51397.",
    "vars": {"K": "/home/j0n3/showcase/olympics/kit"},
    "voice_dir": "${K}/olympics/vo/film",
    # master on the 4 TB disk (/home/j0n3/showcase -> /mnt/4TB/showcase): a ~7.5 GB master does not fit the 500 GB SSD
    "output": {"master": "/home/j0n3/showcase/olympics/edit/olympics-showcase-v3.mkv",
               "proxy": "/home/j0n3/showcase/review/olympics/edit/olympics-showcase-v3-proxy.mp4"},
    "audio": {"game_db": -4, "duck_db": -10, "voice_db": 0, "duck_attack": 0.25, "duck_release": 0.6},
    "clips": clips, "voice": voice, "overlays": overlays, "music_cues": cues,
    "end": {"type": "fade", "dur": 1.2},
}
json.dump(edl, sys.stdout, indent=1)
print(f"\n# {len(clips)} clips, ~{total:.1f} s before transitions", file=sys.stderr)
