# Olympics film — Titan camera unit

Every game capture of the Olympics film. Videos are not in git: masters in `/mnt/500ssd/showcase/olympics/takes/`
(the last retake, 08b v3, in `/home/j0n3/showcase/olympics/takes/`: the SSD reached shoot.py's 8 GB floor), review proxies and
sheets on `http://titan.local:8765/olympics/` (`proxies/<id>.mp4`, `sheets/<id>.jpg`, `sheets/_all.jpg`, `inventory.json`).

- **`inventory.json`** — one entry per delivered shot id: master path, duration, look, sound, demo + demo range,
  camera, cvars, what happens and when (take seconds: phases, announcer lines, marks), flaws, proxy/sheet URLs.
- **Build** — `/home/j0n3/showcase/build-oly`, worktree of fork-build **d99743d9** (branch `showcase-oly`), built like
  `../../titan/README.md` (`make release BUILD_DIR=build/showcase BUILD_MISSIONPACK=0 CFLAGS=-fpermissive`, SDL3 from the
  submodule). cgame/qagame/ui/opengl2 are byte-identical to the Olympics install built from the same commit.
  Map: `oly_stadium.pk3` sha256 `0473d7d8273bc513cfd9688547f40d40dd7ab67e62af312afdf484ed4b869f48` copied from
  `~/Games/openql-olympics/home/baseq3` (its BUILD.txt: built from d99743d9; not a tracked artefact).
- **Look** — `tools/looks/oly-ultra-{clean,hud}.json`: every cvar of the install's `preset-ultra.cfg` (copy in
  `tools/`), plus `r_vertexLight 0 / r_picmip 0 / r_fastsky 0`, 16x aniso, `cg_olyAnnouncer 1` (en),
  `cg_drawDemoHUD 0`, and `r_depthHazeFar 16000 / r_depthHazeAmount 0.12` (the default haze, far 1600 u, turns the
  300 m stadium into a white blob). clean = `cg_draw2D 0`; hud = `cg_draw2D 1`.
- **Demos** (`demos/*.json` = sidecars; the `.dm_91` files stay in `olympics/home/baseq3/demos/` on Titan) — recorded by
  `tools/olyctl.py` (a headless local listen server, `net_enabled 0`, its own home, `com_build 1` so the client is
  named `OpenQL` with no Steam id) + `tools/olyrec.py` (`plans/*.json`): the recording client spectates and `follow`s a
  bot (skill 5) through intro, practice, competition and podium of one event per demo. Sidecar times are wall clock
  from the "recording to" line; renders never ran while recording (a stalled listen server would skew them).
- **Shots** — `tools/specs.py` (all ids, cameras), `tools/batch.py render <ids> [--suffix v2]` writes `shots/` and runs
  `tools/shoot.py` (a copy of the old film's runner with olympics paths) + `tools/oreview.py`; `tools/review_notes.py`
  (chosen take per id, moments, flaws) -> `tools/mkinventory.py`.

Gotchas found on the way: a take whose seek lands at demo second ~0 never advances (keep start - preroll >= 0.5);
`timed` console commands (`wait` frames) run faster than video frames in this build (01c holds TAB for the whole take
instead); several `--cam`s in one `shoot.py still` only apply the first; shooting posts put the start flag inside the
shooter (POV uses `r_znear 48`); course results (timetrial, run, slide, tunnel…) log no `Olympics: mark` line.

## O-51 reshoot (2026-12-30, v3)
Every event got a bot pilot in fork-build **a2d51397** (O-51; O-53 8 ms physics steps, O-52 ghosts, O-49 moving targets,
O-50 chat). The 14 venue-only shots were reshot with a bot doing the event; 13 delivered, `09g` (gjlong) stays the v2
venue shot: its pilot never jumps in a2d51397 (three tries, `plans/p5`, `p7`, `p8`; demos `oly-gjlong-o51x/y/z`).
- **Build** `/home/j0n3/showcase/build-oly2` (worktree, branch `showcase-oly2`, same recipe plus
  `SDL_CFLAGS="-I$PWD/code/SDL3/include -Wno-error=incompatible-pointer-types" SDL_LIBS=/lib64/libSDL3.so.0` and the
  six submodule dirs symlinked to the main checkout). `build-oly` is untouched.
- **Map** the same `oly_stadium.pk3` (sha256 0473d7d8…): `gen_stadium.py` at a2d51397 writes a byte-identical map, station
  json, shader and textures (the only stadium change since d99743d9 is a docstring in `venues/range.py`; the packed
  announcer sounds did not change).
- **Home** `olympics/home-o51` (own `fs_homepath`: the engine extracts each build's gamecode .so into the home).
- **Demos** `home-o51/baseq3/demos/oly-<event>-o51x` from `plans/p5-o51-solo.json` (Sarge skill 5) and
  `p6-o51-icefall.json` (6 bots), olyctl session with `com_build 1`, `name OpenQL`, `g_log games.log`, `oly_ghost 0`,
  `oly_physics cpm`. Sidecars in `demos/`. In a2d51397 strafe, strafejump, rjhigh and the courses log no
  `Olympics: mark` line: the bots' marks come from `Olympics: ghost saved demo <key> <mark>` (an improving attempt)
  and the results lines.
- **Shots** `tools/o51.py` (+ `o51_shots.py`, the cameras; `o51scout.py`, the followed bot's path from demoparse),
  specs `shots/<chapter>/<id>-o51*.json`; takes `/home/j0n3/showcase/olympics/takes/<chapter>/<id>/clean-o51*.mkv`
  (4 TB disk). Retakes have new suffixes (03e, 10i: o51b; 04a, 04b: o51c), earlier takes stay on disk.
- **Inventory** `tools/o51_inventory.py` (+ `o51_notes.py`): a new entry per id right after the old one, which gets
  `superseded_by: <id>-o51`; readers that index by id skip superseded entries (make_edl.py, oly_checks.py, oly_stills.py).
  Proxies/sheets `review/olympics/proxies|sheets/<id>-o51.*`.
