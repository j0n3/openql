# Olympics showcase film

Short showcase (6–8 min) of the OpenQL Olympics mode (GT_RACE + `oly_enable 1`, map `oly_stadium`),
built with the same pipeline as the PR showcase film (`../production.md`, `../titan/`).

- Build: fork-build **d99743d9**. On Titan, `/home/j0n3/showcase/build-oly` (worktree, branch `showcase-oly`).
  v3: the 13 O-51 reshoots from **a2d51397** (`/home/j0n3/showcase/build-oly2`, branch `showcase-oly2`; `titan/README.md`).
- `script.md` — sections, shots, VO lines, captions.
- `vo/` — `script.tsv` (TTS input), `film/<id>-Aiden.flac` (picked takes), `asr.json` (whisper check of every take).
- `comp/olygfx.py` + `captions.json` + `events-d99743d9.json` — caption / zone / title / end-card PNGs (2560×1440 RGBA).
  `python3 comp/olygfx.py build OUT` (needs Pillow). Since 85901676 OpenQL brand v2 (Geist and lockups in `comp/brand/`);
  v3 renders from `/home/j0n3/showcase/olympics/gfx-v2` (v1/v2 used `gfx/`).
- `tools/oly_edit.py` — Titan's `edit.py` plus a `png` overlay type (captions animate in/out).
- `titan/` — capture tools and shot specs from the Titan unit.
- `edit/` — the EDL (with `music_cues`).
Videos never go in git: takes in `/mnt/500ssd/showcase/olympics/takes/` (O-51 and later on the 4 TB disk,
`/home/j0n3/showcase/olympics/takes/`), review proxies in
`/home/j0n3/showcase/review/olympics/` (http://titan.local:8765/olympics/).
