# edit/ — rough cuts

`tools/edit.py` turns one EDL (json) per chapter into a 2560x1440 60 fps master
(HEVC NVENC constqp 14 + FLAC, chapters embedded) and a 1280x720 proxy (H.264 + AAC).

```
tools/edit.py plan     edit/09-edgechips.json    # timeline, voice placements, warnings (overlaps, bad outs)
tools/edit.py render   edit/09-edgechips.json    # master + proxy (+ .plan.txt, .chapters.json/.txt)
tools/edit.py render   edit/09-edgechips.json --proxy-only --from 20 --to 30
tools/edit.py chapters edit/00-cold.json edit/09-edgechips.json   # film chapter list (YouTube format)
tools/edit.py stems    edit/09-edgechips.json    # <id>-stems/: <id>-game.wav (ducked) / -voice.wav / -sfx.wav
```

Picture is composited frame by frame (numpy, RGB, showcomp's decoder and pill
style), so every cut, dissolve and overlay lands on an exact frame. Sound is one
ffmpeg graph: game sound of the clips that carry it, ducked under the voice, and
the voice lines.

## EDL

```jsonc
{
  "id": "09-edgechips",
  "vars": {"T": "/mnt/500ssd/showcase/takes/09-edgechips"},     // ${T} in paths; relative paths = repo root
  "output": {"master": "edit/09-edgechips/…-rough-v1.mkv", "proxy": "review/edit/…-rough-v1.mp4"},
  "audio": {"game_db": 0, "duck_db": -9, "voice_db": 0, "duck_attack": 0.25, "duck_release": 0.6},
  "clips": [                                   // played in order
    {"name": "card", "src": "comp/09-edgechips/09-card.mov", "in": 0, "out": 3, "marker": "09 · Edge chips"},
    {"name": "hook", "src": "${T}/09b2-ledge-flicker/on.mkv", "in": 0, "out": 3.5, "game": true},
    {"name": "flicker", "src": "comp/…flicker-take2.mov", "in": 0, "out": 4.8,
     "game": {"src": "${T}/09b2-ledge-flicker/on.mkv", "in": 0},      // sound from the take under a comp
     "trans": {"type": "dissolve", "dur": 0.3}},                     // from the previous clip
    {"name": "loupe", "src": "…", "in": 0, "out": 2.7, "hold": 2.0}, // freeze the last frame 2 s
    {"name": "gap", "black": 0.5}
  ],
  "end": {"type": "fade", "dur": 0.6},         // optional fade to black at the very end
  "voice": [ {"id": "09-01", "clip": "flicker", "at": 0.5} ],    // vo/pilot/<id>-*.flac, at = s after clip start
  "sfx": [ {"id": "click", "clip": "flicker", "at": 0.8, "gain": 0},           // audio/sfx/<id>.wav
           {"id": "riser", "clip": "lines", "at": 0, "end_on": true, "gain": -12} ], // end_on: ends AT the time
  "music_cues": [ {"kind": "hit", "clip": "card", "at": 0, "note": "card slam"},     // or {"t": 12.3, ...} absolute
                  {"kind": "out", "clip": "footer", "at": 3.0, "note": "chapter out"} ],
  "overlays": [ {"type": "tag", "text": "#11", "sub": "lava", "clip": "L1", "until_clip": "00d", "slot": 0} ]
}
```

- **trans**: `cut` (default) · `dissolve` (overlaps the previous clip by `dur`) ·
  `dip` (previous fades to black over dur/2, this one fades in over dur/2, no overlap) ·
  `fade` (fade in from black). Sound follows: dissolves cross-fade, dips go through silence.
- **game**: `true` = the clip's own sound, `{src, in}` = sound from another file (a comp has
  none), absent = silent (slow motion, freezes, cards). `game_db` per clip trims a quiet take.
- **voice**: ducking is automatic: game sound drops `duck_db` from `duck_attack` s before a
  line to `duck_release` s after it.
- **sfx**: one-shots from `audio/sfx/` (made by `tools/sfx.py`: hit, click, whoosh, riser, subdrop,
  tick), not ducked; `end_on` places a riser so it ends on the given time (a cut).
- **marker**: a chapter starts at this clip (written to `.chapters.txt`, `.chapters.json`
  and into the master/proxy).
- **overlays**: `tag` = PR tag stacked on the right edge (`slot` = row, `scale` default 1.25),
  sliding in from the right edge over `slide` frames (default 6) from its first frame; a lime
  flash fades after it.

## Music (decision, round 8: both units)

The film is cut **without music**: no temp music in any EDL, nothing waits on it. Music comes after picture
lock (likely generated tracks, one per block), fitted to markers:

- **music_cues**: where a score should land. `kind` is `hit` (card slam, big impact), `swell` (a build),
  `drop` (strip down: freezes, gags) or `out` (chapter out). Position by `clip` + `at` (seconds into the
  clip, follows re-edits) or absolute `t`. `plan` lists them; `render` writes them into `.chapters.json`.
- **stems**: the mix is rebuilt from the EDL at any time; `edit.py stems` writes game (already ducked under
  the voice), voice and sfx separately, so music can be ducked under the voice later.
- Loudness of rough cuts is informational. The final pass (−16 LUFS ±0.5, true-peak limiter at −1 dBTP)
  runs once the music is in.
