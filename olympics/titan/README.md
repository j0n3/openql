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
