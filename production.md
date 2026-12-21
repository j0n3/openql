# OpenQL showcase — production bible

Every agent working on the showcase reads this first. The creative side is in
`treatment.md` (same folder); this file is the plumbing.

## Deliverable
"One Frame at a Time": a technical showcase of OpenQL's 14 planned pull requests.
2560×1440, 60 fps, English, ~12–14 min, OpenQL branding (wordmark
`content/pak01/gfx/openql/overtake.svg`, lime `#c0ff21`, off-white `#f6f7fa`,
near-black `#0b0b0c`, Barlow Regular/Bold from `content/pak01/fonts/`).
Nobody is named in the film (no people, no project maintainers).

## Machines and roles
- **Titan** (Linux, NVIDIA): renders (all game captures), compositing of game
  footage, final assembly. Owns `/home/j0n3/showcase/` (on the SSD).
- **Corvus** (this Mac): script, voice (Qwen3-TTS through MLX, only runs here),
  graphics templates, compositing code developed against stills.
  Work area: `/Users/j0n3/src/j0n3/openql/.work/SHOWCASE/`.
- There is no SSH between them. Code and small assets (scripts, wav, png, json)
  travel through the git branch **`showcase/kit`** on `origin`
  (`j0n3/openql`); never put videos in git. Titan serves
  `/home/j0n3/showcase/review/` read-only over HTTP on the LAN
  (`http://titan.local:8765/`) so Corvus can fetch review frames and proxies.

## Titan layout (`/home/j0n3/showcase/`)
Keep (results): `takes/`, `comp/`, `edit/`, `audio/`, `review/`.
Regenerable (can be rebuilt any time): `build/`, `scout/`, `tmp/`, `logs/`.
- `build/` — a git worktree of `j0n3/openql` pinned to one commit (the
  showcase build). Never updated in the middle of a chapter without saying so.
- `home/` — `fs_homepath` for every capture: its own `qzconfig.cfg`, symlinks
  to maps and demos. The user's real config is never read or written.
- `shots/<chapter>/<shot>.json` — shot specs (below).
- `takes/<chapter>/<shot>/<variant>.mkv` — raw captures, lossless or
  near-lossless, plus `<variant>.json` (exact cvars, commit, command line).
- `scout/<chapter>/` — screenshots used to choose cameras.
- `comp/<chapter>/<shot>_<device>.mov` — composited pieces (flicker, wipe,
  heat, grid, loupe), plus a 1280×720 h264 proxy copy in `review/`.
- `edit/` — edit decision list, chapter list, final renders.
- `review/` — what Corvus looks at: contact sheets (jpg), proxies (mp4),
  `index.json`.

**No agent deletes or moves directories.** New attempts get new names
(`take2`, `v2`); cleanup is a single later step decided by the user.

## Shot spec (`shots/<chapter>/<shot>.json`)
```json
{
  "id": "09-edgechip-ledge",
  "map": "courtyard",
  "demo": "path/to/demo.dm_91 or null (then devmap + setviewpos)",
  "start": 61.0, "end": 67.0,
  "timescale": 1.0,
  "camera": ["dc move 61 67 100,200,80 400,200,80 70 smooth 5,90,0"],
  "base_cvars": {"r_edgeChip": "0"},
  "variants": {"off": {}, "on": {"r_edgeChip": "1"}},
  "latched": true,
  "notes": "what the shot must show"
}
```
`base_cvars` is the showcase look shared by every variant (all other effects
fixed), so a variant differs from another only by the cvars it lists.

## Capture rules
- 2560×1440, `cl_videoFrameRate 60`; slow motion with `timescale s` and
  `cl_videoFrameRate 60/s²`… or simply capture at `timescale s` and
  60 fps and retime in compositing — the runner must say which one it did.
- A/B variants must be pixel-comparable: same demo, same camera, same frame
  times; lossless (or near-lossless) encoding so a difference map shows the
  effect, not compression noise. Determinism is checked once: two captures of
  the same variant must differ by ~0.
- Each take records its exact cvars, the build commit and the command line.

## Camera language (from `code/cgame/cg_director.c`)
Travelling `dc key` splines (drone flights between places), `dc move` dollies,
`dc orbit`/`dc spin`, `dc chase`/`dc ride`/`dc follow`, `dc eye`, `dc vertigo`
(dolly zoom), `dc look`, `dc focus`/`dc rack` (depth of field), `dc zoom` (TV
zoom), `dc roll` (dutch), `dc shake` (handheld), `dc hide`, `dc ramp <cvar>`
(live sweeps), `dc fade`, `dc freeze <t> <s>` (world stops, camera keeps
moving), `dc where`/`dc trace` (scouting).

## Voices
Narrator **Aiden**, co-host **Ryan** (Qwen3-TTS 12 Hz 1.7B CustomVoice presets).
One wav per line, 48 kHz, named `<chapter>-<nn>-<speaker>.wav`.

## Reporting
Every agent ends with: what it produced (exact paths), what it checked and how,
what it could not do. Never claim a check that was not run.
