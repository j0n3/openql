"""Write the two cold-open v4 EDLs (second unit): standalone showcase and film open (~45 s)."""
import json
E = "/mnt/500ssd/showcase/edit/2u"
C = "/home/j0n3/showcase/overflow-2u/comp/00-cold"
NOTE = ("cold open v4 (director's brief, user-approved): first person on real Lowest settings (tools/looks/lowest.json), "
        "slowing into the freeze, camera out to the orbit; Lowest -> STOCK -> OPENQL -> layers on the frozen 00b3 orbit "
        "(build-next 2358b389, com_seed 1). Visible layers measured against launch-to-launch floors in "
        "review/checks/stock/cold-v4-steps.json and cold-v4-unfreeze-13.json; not visible here: #9 edge chips, lava (not in frame); "
        "#13 only in the unfreeze. Notes: review/checks/stock/cold-v4-results.md")

# ---- standalone ----
segs = ["sa-02-lowest-stock", "sa-03-stock-openql", "sa-04-lights", "sa-05-smoke", "sa-06-ao", "sa-07-blood", "sa-08-flare", "sa-09-grade"]
clips = [{"name": "black-in", "black": 0.5, "marker": "Cold open, layer by layer"},
         {"name": "entry", "src": f"{C}/sa-01-entry.mp4", "in": 0, "out": 7.0, "trans": {"type": "fade", "dur": 0.8}}]
sfx = [{"id": "whoosh", "clip": "entry", "at": 0.3, "gain": -10}, {"id": "subdrop", "clip": "entry", "at": 3.0, "gain": -4}]
cues = [{"kind": "swell", "clip": "entry", "at": 0.0, "note": "first person, lowest settings"},
        {"kind": "drop", "clip": "entry", "at": 3.0, "note": "freeze, camera leaves the eye"}]
for s in segs:
    clips.append({"name": s, "src": f"{C}/{s}.mp4", "in": 0, "out": 21.0, "trans": {"type": "dissolve", "dur": 0.4}})
    sfx.append({"id": "hit", "clip": s, "at": 0.0, "gain": -14})
    sfx += [{"id": "click", "clip": s, "at": float(t), "gain": -2} for t in (3, 6, 9, 12, 15)]
    sfx.append({"id": "tick", "clip": s, "at": 18.0, "gain": -6})
    cues.append({"kind": "hit", "clip": s, "at": 0.0, "note": s[6:] + ": new step"})
clips.append({"name": "sa-10-unfreeze", "src": f"{C}/sa-10-unfreeze.mp4", "in": 0, "out": 11.36, "trans": {"type": "dissolve", "dur": 0.4}})
sfx += [{"id": "hit", "clip": "sa-10-unfreeze", "at": 0.25, "gain": -10}, {"id": "click", "clip": "sa-10-unfreeze", "at": 3.43, "gain": -2},
        {"id": "tick", "clip": "sa-10-unfreeze", "at": 6.86, "gain": -6}]
cues += [{"kind": "swell", "clip": "sa-09-grade", "at": 0.0, "note": "last layer"},
         {"kind": "hit", "clip": "sa-10-unfreeze", "at": 0.25, "note": "the blast"},
         {"kind": "out", "clip": "sa-10-unfreeze", "at": 9.86, "note": "out"}]
sa = {"id": "00-cold-showcase", "title": "Cold open, layer by layer (standalone)",
      "output": {"master": "/home/j0n3/showcase/overflow-2u/edit/00-cold/00-cold-showcase-rough-v4.mkv",
                 "proxy": "review/2u/edit/00-cold-showcase-rough-v4.mp4"},
      "audio": {"game_db": 0, "duck_db": -9, "voice_db": 1.0}, "end": {"type": "fade", "dur": 0.8},
      "clips": clips, "voice": [], "sfx": sfx, "music_cues": cues, "notes": NOTE}
json.dump(sa, open(f"{E}/00-cold-showcase-v4.json", "w"), indent=1)

# ---- film ----
orb = f"{C}/film-02-orbit.mp4"
win = [("LO", 0, 1), ("ST", 1, 3), ("OQ", 3, 5), ("L2", 5, 7.5), ("L3", 7.5, 9.5), ("L4", 9.5, 11.5), ("L5", 11.5, 14), ("L7", 14, 16.5), ("L9", 16.5, 20)]
clips = [{"name": "black-in", "black": 0.6, "marker": "Cold open"},
         {"name": "00a", "src": f"{C}/film-01-entry.mp4", "in": 0, "out": 7.0, "trans": {"type": "fade", "dur": 1.0}}]
for i, (n, a, b) in enumerate(win):
    c = {"name": n, "src": orb, "in": a, "out": b}
    if i == 0:
        c["trans"] = {"type": "dissolve", "dur": 0.25}
    clips.append(c)
clips += [{"name": "00d", "src": f"{C}/film-03-heat.mp4", "in": 0, "out": 1.5},
          {"name": "00e", "src": "/home/j0n3/showcase/overflow-2u/takes/00-cold/00f-unfreeze/L9-grade-next.mkv", "in": 0, "out": 3.43},
          {"name": "black-mid", "black": 0.5},
          {"name": "title", "src": "comp/title/title-6s.mov", "in": 0, "out": 6.0, "marker": "Title"}]
tags = [("#5", "light and shadows", "L2"), ("#6", "smoke", "L3"), ("#7", "AO, bounce light", "L4"), ("#12", "blood, wet floor", "L5"),
        ("#8", "flare, dirt", "L7"), ("#4", "grade", "L9"), ("#13", "rocket, shockwave", "00e")]
film = {"id": "00-cold", "title": "Cold open + title",
        "output": {"master": "/home/j0n3/showcase/overflow-2u/edit/00-cold/00-cold-rough-v4.mkv", "proxy": "review/2u/edit/00-cold-rough-v4.mp4"},
        "audio": {"game_db": 0, "duck_db": -9, "voice_db": 1.0}, "clips": clips,
        "voice": [{"id": "00-01", "clip": "00a", "at": 3.3}, {"id": "00-02", "clip": "ST", "at": 0.1}, {"id": "00-03", "clip": "OQ", "at": 0.4},
                  {"id": "00-04", "clip": "L9", "at": 0.6}, {"id": "00-05", "clip": "00d", "at": 0.25}],
        "sfx": [{"id": "whoosh", "clip": "00a", "at": 0.4, "gain": -9}, {"id": "subdrop", "clip": "00a", "at": 3.0, "gain": -3}] +
               [{"id": "hit", "clip": n, "at": 0.0, "gain": -16} for n, _, _ in win[1:]] +
               [{"id": "riser", "clip": "00d", "at": 0.0, "end_on": True, "gain": -8}, {"id": "hit", "clip": "00d", "at": 0.0, "gain": -5},
                {"id": "whoosh", "clip": "00e", "at": 0.05, "gain": -10}, {"id": "hit", "clip": "00e", "at": 0.25, "gain": -8},
                {"id": "hit", "clip": "title", "at": 0.05, "gain": -2}],
        "music_cues": [{"kind": "swell", "clip": "00a", "at": 0.0, "note": "first person on lowest settings: build"},
                       {"kind": "drop", "clip": "00a", "at": 3.0, "note": "freeze, camera out of the eye"},
                       {"kind": "hit", "clip": "ST", "at": 0.0, "note": "STOCK"},
                       {"kind": "hit", "clip": "L2", "at": 0.0, "note": "layer steps start (L2..L7)"},
                       {"kind": "swell", "clip": "L7", "at": 0.0, "note": "rise into the full look"},
                       {"kind": "hit", "clip": "L9", "at": 0.0, "note": "full look"},
                       {"kind": "hit", "clip": "00e", "at": 0.25, "note": "unfreeze: the blast (#13 lands here)"},
                       {"kind": "out", "clip": "black-mid", "at": 0.0, "note": "cut to black before the title"},
                       {"kind": "hit", "clip": "title", "at": 0.0, "note": "title slam"}],
        "overlays": [{"type": "tag", "text": t, "sub": s, "clip": c, "until_clip": "00e", "slot": i} for i, (t, s, c) in enumerate(tags)],
        "notes": NOTE}
json.dump(film, open(f"{E}/00-cold-v4.json", "w"), indent=1)
print("written")
