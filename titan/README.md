# Titan render workshop

Copies of what runs on Titan under `/home/j0n3/showcase/` (the live copies are
in `tools/` and `shots/` there; this folder is refreshed from them).

## Build
`/home/j0n3/showcase/build` = git worktree of `fork-build` pinned at
**b92d2f24** (local branch `showcase-build`), built with the usual recipe
(relative `BUILD_DIR=build/showcase`, no Makefile change needed). Game dir:
`build/build/showcase/release-linux-x86_64`, plus `ffmpeg` -> `tools/ffmpeg-wrapper.sh`.
`home/` is the capture `fs_homepath`: a fresh empty `qzconfig.cfg` at every launch,
workshop pk3s linked as `ws_<item>_<name>.pk3` (and `fs_skipWorkshop 1`, so a
capture never depends on Steam's subscriptions), demos linked under
`home/baseq3/demos/{steam,broadcast,q3demos}`. Stock maps come from Steam's
`pak00.pk3` (found by the engine through `fs_steampath`, read-only).

## Session 2 (2026-12-21): what changed
- **Takes** go to `/mnt/500ssd/showcase/takes/` (SSD; `SHOWCASE_TAKES` overrides). The first tests stay in `/home/j0n3/showcase/takes/`.
- **`quality`** spec key: `lossless` (HEVC NVENC lossless) for variants that feed Heat/Flicker/Wipe/Grid; `master` (HEVC NVENC constqp 14: mean |dY| 0.78 against lossless, 2 % of pixels off by more than 2, none by more than 8, ~17-35 MB/s against ~100-150) for single-variant shots. Default: lossless when the spec has 2+ variants, else master.
- **Audio**: 1x takes carry the game sound in the mkv (FLAC 48 kHz; SDL dummy audio device, nothing reaches Titan's speakers); slow-motion takes are silent. `"sound": false` turns it off.
- **Look**: `showcase-v1` is the default (see `look.md`): everything on in b92d2f24 (r_effectsStatus 29 on, 0 FAIL), `r_enableBloom 0`, and nothing that can name a person (`cg_draw2D 0`, `cg_drawSprites 0` hides the chat balloon and medals).
- `shoot.py still ... --cam "dc ...; dc ..."` (repeatable): stills from several cameras in one launch; `dc at <t>` inside a cam previews a frozen timeline.
- Edge-chip cost: `tools/cost_edgechip.py` -> `checks/edgechip-cost.json`.
- Review server: systemd user unit `showcase-review` (survives the agent's session; not lingering, so it stops if the user logs out).

## shoot.py
```
tools/shoot.py render shots/<chapter>/<shot>.json [--variants a,b] [--suffix take2] [--codec nvenc-lossless]
tools/shoot.py console <demo> <time> "dc where pov" "dc trace x,y,z x,y,z"   # scouting
tools/shoot.py still   shots/<chapter>/<shot>.json <variant> <t> [<t> ...]  # jpg stills into scout/
```
Example: `tools/shoot.py render shots/00-tests/edgechip-ab.json --suffix v3`

- Headless (`com_headless 1`): no window, no focus stealing. Renders hold the
  shared GPU lock (`/mnt/500ssd/ioquakelive/work/gpu-bench.lock`), one at a time.
- Every variant: look + `base_cvars` + variant cvars as `+set` at launch (latched
  cvars apply) and `set` again after the demo loads. `latched: true` -> a launch
  per variant; `latched: false` -> one launch, demo reloaded per variant, and a
  latched cvar that differs between variants stops the take.
- Optional spec keys: `look` (default `showcase-v0` = cine preset v6 with the
  natural grade; `null` = engine defaults), `preroll` (demo seconds captured and
  trimmed before `start`, default 1.0, so TAA/exposure/smoke are warm on frame 0),
  `frames`, `fps`, `size`, `commands`.
- Exact frame count: N = (end - start + freezes) / timescale x fps. The wrapper
  passes `-frames:v N`; ffmpeg stops reading and the engine closes the video by
  itself. Takes are never overwritten (`--suffix`, or `--force`).
- **Slow motion = game timescale with a 60 fps capture, no retime**: in this build
  each `video` frame advances 1000/60 x timescale ms of demo time (cl_main.c;
  the comment above that code is stale). Verified: 0.25x frame 4k = 1x frame k.
- Output: `takes/<chapter>/<shot>/<variant>.mkv` (HEVC NVENC **lossless**,
  yuv420p BT.709 limited, as the engine hands it over) + `<variant>.json`
  (spec, cvars set and read back, build commit + dirty files, game command
  line, console lines, ffmpeg command, frames, speed, size).
- `video` needs demo playback: a spec without a demo is refused (record one first).

## Checks (2026-12-21, numbers in `checks/`)
| check | result |
|---|---|
| determinism (same variant, two launches) | mean abs dY 0.031 (max 0.057) code values; 0.20 % px > 2 (ambient particles) |
| latched A/B r_edgeChip 0/1 (truck past ts_ca1 arch) | mean 0.222 (max 1.086); 1.79 % px > 2 (max 8.9 %), on the chipped edges |
| live sweep `dc ramp r_filmLutStrength 0 1` | diff vs LUT 1: 1.78 -> 0.057 (noise floor) by the last frame |
| slow motion 0.25 | 360/360 frames, no repeated frame (min consecutive diff 1.70) |
| codecs | ffv1 / x264 qp0 = nvenc-lossless within run noise; nvenc QP4 error 0.94 (rejected) |
| speed | quiet view ~110 capture fps (~80-98 s of footage per render minute), explosions/smoke ~40 fps (~22-26); + ~10 s per launch |
| size | ~97 MB per second of footage (5.8 GB per minute) at 2560x1440 lossless |

## review.py
Proxies (1280x720 h264), contact sheets, flicker (A/B every 0.8 s with cvar
pills), heat (|dY| above the 2-level noise floor x gain, dark -> lime -> white)
into `review/`, plus `review/index.json`. Served read-only at
`http://titan.local:8765/` (python http.server, PID in `logs/review-server.pid`).

## demos-tools
The scripts that built `review/demos.json` (inventory of every .dm_91 on Titan +
ranked moments). The json itself stays on the review server (it names players).
