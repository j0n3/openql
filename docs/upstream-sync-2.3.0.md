# Upstream sync: Splicho/openql 2.3.0 vs fork-build

Date: 2026-12-29. §1–§7 are the analysis, written before the merge. **The merge itself is done:** branch `t3/merge-upstream-splicho-2-3-0-into-fork`, merge commit `1aed3ab0`, then four follow-up commits. See [§8](#8-the-merge-as-done) for what was actually done and how it was checked. Nothing was pushed and no PR was touched.

| | |
|---|---|
| fork-build | `92eac4db` (Merge R-06) |
| upstream/main | `c84d5782` "release: 2.3.0" (2026-12-26) |
| merge-base | `f875d386` (release 2.2.43, 2026-12-15) |
| fork-build only | 453 commits |
| upstream only (`HEAD..upstream/main`) | 29 commits: 24 non-merge commits and 5 merges |

## TL;DR

- **Upstream has much less new material than its diff from the merge-base suggests.** About 370k of the +371k lines are our own PR #13 code, which upstream merged as `2339148f` from our commit `b112843d`. That commit is already in fork-build. This includes almost all of `content/pak01`, the `misc/luts` files and the GL2 fx files. The 5 merge commits add nothing we lack.
- **The real new material is about 10.9k lines in 449 files.** It splits into the PlusPlus integration (`31f04736`, about 10.2k lines: 75 code files, 36 tests and scripts, 19 `deps/ioql-headless` files, 6 `contrib/ioql` files, and about 50 media files) and about 15 small QuakeZero and community fixes.
- **The trial merge has 27 conflicting files and 37 hunks, all small.** None is in renderergl2 except `tr_smoke.c`, where both sides made the same rename. I resolved them in the trial tree in about 20 minutes. The merged tree then **built cleanly** on macOS arm64 with `make release` (client, opengl1/2, vulkan, cgame/qagame/ui). 14 of the 15 PlusPlus unit tests pass on macOS. The 15th, `plusplus_menu`, links only on Linux and also fails to link on plain upstream/main on macOS. **The merged tree passes every stage of `misc/olympics/check.sh`:** game modules, records, HUD, guid, overbright, dst alpha, ssgi, flood/respawn, stadium map build (bots on), SIGTERM, the full smoke (43 events, 5 rounds, 35 stations), VQ3 smoke, smoke-can-fail, the Steam-config smoke and the bad-Steam-config smoke. The tool's 30-minute background limit stopped the single run at the start of the Steam-config stage. I ran the last two stages again on their own, with the same commands as `check.sh`, and both passed. So no single run printed `OLYMPICS CHECK OK`, and the real merge must still get one uninterrupted run.
- **Recommendation: merge `upstream/main` into fork-build now,** as one merge commit with the resolutions listed below. Estimated effort is **half a day to one day**, including Olympics checks, a Titan/Windows build and a manual play check. The PlusPlus code is off by default (every `pp_*` cvar defaults to 0 or ""). It does not change how we look or play unless someone enables it.

## 1. Classification of upstream commits

`git cherry -v HEAD upstream/main` marks only `cf38521b` as patch-equivalent. Several others are equivalent in content even though their patch-id differs. The "simulated cherry-pick" column comes from `git merge-tree --write-tree --merge-base=C^ HEAD C`, which shows whether the commit would cherry-pick alone onto fork-build. Many of those conflicts are only ordering dependencies: version-string chains, or later commits that need the PP files from `31f04736`.

Classes: **a** = already in fork-build in equivalent form; **b** = new and independent; **c** = new and overlapping with our code (conflict or semantic interaction).

| Commit | Description | Class | Simulated cherry-pick | Value to us |
|---|---|---|---|---|
| `2339148f` (merge) | Merge PR #13 (our `b112843d`): GL2 fx, pak01 content, LUTs | a | n/a | none; we already have it. The merge resolution adds only `cg_poiMaxPixels` from upstream `6ef4b71e`, which we have too |
| `01a7cee8`, `99f5cde3`, `f5c32cc7`, `84f4d637` (merges) | `main` merged into upstream's `j0n3/enhanced-graphics` integration branch | a | n/a | none; both parents are in fork-build |
| `6fa0a6eb` | Windows build fixes for PR #13: `clock_gettime` → `trap_Milliseconds` on _WIN32, `near` renamed to `nearBrick` in `tr_smoke.c`, our fx files added to `misc/msvc/*.vcxproj` | a (code) / b (msvc) | conflict in 5 files (we fixed the same issues with `CG_Microseconds()` and `isNear`) | medium: the msvc projects auto-merge. Our files added since b112843d still need adding by hand |
| `b87dd46e`, `1df32dce`, `f74f5d3c`, `b278c1ea`, `373ec43d`, `bd78ca18`, `66b6c341` | prerelease version bumps and release notes | b | `q_shared.h` version-chain conflicts only | low; version string |
| `c84d5782` | release 2.3.0: `PRODUCT_VERSION "2.3.0"` and release notes | b | version-chain conflict | needed to match upstream's version and auto-update numbering |
| `d700b5ab` | Rename "ioquakelive"/"openql" to "OpenQL" in headers of our fx files and LUT titles | a | conflict in the LUTs and `make_luts.py` (we have "OpenQL", they have "openql") | none; keep ours |
| `31f04736` | **PlusPlus 2.2.41-pp.1 integration** (see §3) | c | conflict in 9 files | high if we want ++ (frame pacing, hit beeps, ++ menu); otherwise inert |
| `017f6a3a` | GL2 HUD batch: start a fresh batch so chat bubbles don't grow | a | add/add conflict in `tests/gl2_hud_batch.py` | none; same fix as our `35a041f1`. Keep our test, which stubs our edge-chip symbols |
| `cf38521b` | Portal camera roll read from the QL entity field | a | clean (patch-id equal) | none |
| `40d6126c` | Holographic CTF flags consistent with `cg_flagStyle 2` | b | clean | small visual fix |
| `56aabfb1` | Animate all 16 reward medals, with static fallback (240 png frames) | b | clean | nice to have; +240 small files in pak01 |
| `54b188fb` | `ch_chatScale` plus a HUD slider (text, avatars, spacing) | b | clean | useful for videofrag readability |
| `38f9d905` | Remove the bottom-left version watermark and `cg_drawVersion` | c | conflict in `cg_draw.c` (we changed `CG_DrawVersion` to show `ioql_build`) | decide: upstream drops it. The trial took the removal and kept our Olympics HUD |
| `82847146` | Enemy weapon brightness slider (fullbright skins) | b/c | conflict in `ui_settings_table.h` (neighbouring rows) | useful; the full merge resolves it automatically |
| `b9b0431a` | Crosshair 11 keeps its centre and border across texture modes | b | clean | small |
| `b3998b93` | Enemy LG opacity respected across OSP and ++ beam styles; faded OSP shaders | c | conflict (needs PP, and our `cg_weapons.c` LG code) | medium. **Semantic interaction** with our fx lightning styles (§3) |
| `e59d98c0` | Round stock crosshair 11 and custom Dot (gl1/gl2/vk `tr_image.c`) | c | conflict in 4 files alone (needs `b9b0431a`); auto-merges in the full merge | small |
| `6823714d` | Freeze Tag: frozen anims stop, thaw-message crash fixed, team/enemy ice colours, frozen HUD | c | conflict in `cg_players.c` (our dead-body fade, FX-55) plus PP files | **important if we run Freeze Tag**: it fixes a crash |
| `4c9f3c34` | Workshop download progress for the active Steam item | b | clean | useful |
| `94ff4021` | Stage SDL3 dylib in the macOS app; `make-macosx-app.sh` version from `q_shared.h` | b | clean | relevant to our macOS bundle |

## 2. Trial merge: `git merge --no-commit --no-ff upstream/main`

27 files conflict with 37 hunks in total. Every other file auto-merged: 449 files changed, +10,876 / −222. The merge was then aborted.

### By area

| Area | File | Hunks | What each side did | Trial resolution |
|---|---|---|---|---|
| renderergl2/fx | `code/renderergl2/tr_smoke.c` | 2 | Both renamed `near` (a Windows macro). We used `isNear`, they used `nearBrick` | ours |
| cgame (fx) | `cg_ambient.c`, `cg_eventfx.c`, `cg_gorefluid.c` | 2 each | Profiling timer. We use the shared `CG_Microseconds()`; they added `!_WIN32` guards around `clock_gettime` | ours |
| cgame (fx) | `cg_lavafx.c` | 1 | same | ours |
| cgame | `cg_draw.c` | 2 | (1) `CG_PaintHudMenus`: we call `CG_OlympicsHudItems()`, PP adds `if (CG_PPReplayHud()) return;`. (2) We rewrote `CG_DrawVersion` and added the Olympics HUD box; they deleted `CG_DrawVersion` | (1) Olympics first, then the PP replay. That keeps Olympics items outside the HUD-cache recording. (2) Drop `CG_DrawVersion`, keep the Olympics box |
| cgame | `cg_main.c` | 1 | Cvar ranges: we raised `cg_plasmaStyle` to 7 and `cg_railStyle` to 6 (fx styles); PP raised `cg_playerLean` to 3 | combine all three |
| cgame | `cg_players.c` | 2 | (1) Shadow: we early-out on `CG_PlayerOccluded`; PP adds a shadow decal cache. (2) Dead-body colour: we fade over `cg_deadBodyFade` (FX-55); Freeze Tag also darkens `PW_FREEZE` players | (1) both. (2) our fade, with the condition widened to `PW_FREEZE` (see risks) |
| cgame | `cg_event.c` | 1 | death sound: we add gore death bleed; PP adds `pp_muteHurt` | both |
| cgame | `cg_playerstate.c` | 1 | includes: `cg_respawn.h` vs `bg_hitbeep.h` | both |
| cgame | `cg_weapons.c` | 1 | `CG_LightningBolt` locals: our `style, fxStyle, opacity`; PP's `hide` | both (duplicate `anim` removed) |
| ui | `code/ui/ui_settings.c` | 1 | `ST_DrawPage`: our help-pane height; PP's `inMatch` local | both |
| qcommon/steam | `code/qcommon/common.c` | 1 | `Com_Init`: our `com_frameTimeLog`; PP's `PP_Init()` | both |
| qcommon/client | `code/client/cl_update.c` | 1 | We made `CL_UPDATE_REPO` overridable (`#ifndef`) | ours |
| renderer API | `code/renderercommon/tr_public.h` | 1 | `REF_API_VERSION`: ours 16 (video capture, `MapLamps`, `AddAreaLightToScene` in refexport); theirs 15 (`PresentGate`, `PacingActive` in refimport) | **17** |
| build | `.gitignore` | 1 | `.work/` vs `/pp-linux/` | both |
| content | `content/pak01/luts/*.cube` (9 files) | 1 each | LUT title "OpenQL …" vs "openql …" | ours |
| content tooling | `misc/luts/make_luts.py` | 3 | same casing | ours |
| tests | `tests/gl2_hud_batch.py` (add/add) | 3 | Same test. Ours stubs `RB_EdgeChip*` (edge chips exist in our GL2); theirs uses `os.name` | ours |
| Makefile, msvc | none | 0 | `Makefile` (PP `ioql` targets), `misc/msvc/cgame.vcxproj` and `opengl2.vcxproj` auto-merged | — |

No conflict in renderergl1, renderervk, the client except `cl_update`, or `steam.c` itself. The PP edits to `tr_bsp.c`, `tr_surface.c`, `tr_model.c` and `tr_shade_calc.c` in all three renderers, and to `cl_main.c`, `cl_input.c` and `sdl_input.c`, all auto-merged.

### Biggest semantic (non-textual) points

1. **`REF_API_VERSION`** must become a new number (17). Both sides added members to the refexport/refimport structs. Git only conflicts on the number, but a wrong number would let mismatched renderers load.
2. **`CG_LightningBolt`**: PP's `hide` (`pp_beam`, `pp_hideBeams`, `pp_beamOpacity 0`) only gates the classic `RT_LIGHTNING` path. Our fx beam styles (`CG_LightningFxStyle() >= 0`) jump past it, so `pp_hideBeams`, `pp_hideLG` and `pp_beam` don't affect our styles 15+. `cg_enemyLightningOpacity` already reaches our styles through `CG_LightningOpacity`. This is not a bug, but the follow-up is to honour `hide` in the fx path.
3. **Freeze Tag plus FX-55 dead-body fade**: `CG_DeadBodyDarkenFrac` times the fade from the death animation. A frozen player is not `EF_DEAD`, so it needs checking (frozen → full dark at once). The fix is to return 1.0 when `PW_FREEZE` is set.
4. **HUD cache (`pp_hudCache`, default 0)**: it replays the recorded flat HUD for up to 4 ms. Its key covers health, armor, weapon, ammo and scores, but not Olympics state. Calling `CG_OlympicsHudItems()` before the replay keeps our items live.
5. **Prediction cache (`pp_predict`, default 0)**: it reuses the last `Pmove` result when the command, time, tracemask and player state are unchanged. It does not key on our Olympics physics mode (`cgs.olympicsPhysics`), so it may need to add it or turn itself off in Olympics.
6. **Frame pacing (`pp_pacing`, default 0)** replaces part of `Com_Frame`'s sleep logic. It turns itself off for timedemo, demos and recordings (`CL_SubMsecFrames`), so our capture and director tooling should not be affected. This still needs a capture check with it on.

## 3. The PlusPlus integration (`31f04736`)

**What it is:** a port of jcStani's **PlusPlus 5.0.1** (MIT, `COPYING.plusplus.txt`). It is a competitive client patch for ioQuakeLive, released by Splicho as "ioQuakeLive ++ 2.2.41-pp.1" (`RELEASE-PP.md`) and folded into OpenQL 2.3.0 as **Settings → ++**. Almost all of it is header-only modules included from existing files (`pp_*.h`), so the edits to existing files are small hooks.

| Area | What it adds | Our overlap |
|---|---|---|
| qcommon | `pp_frame.h`, `pp_timing.h` and `pp_stats.h`: fractional frame deadlines, `com_maxfps` up to 8000, frame-time and percentile stats, deferred `Steam_Frame` (`pp_deferSteam`). `pp_port*.h`: compares NAT/port quality (`pp_portCheck`) | `common.c` `Com_Frame` and `Com_Init` (our `com_frameTimeLog`, precise frame timing): one conflict, combined |
| client | late input and mouse batching (`cl_input.c`, `sdl_input.c`); pause-safe timeout; `pp_hitgain.h` hit-sound gain; `PresentGate` and `PacingActive` for renderers | `cl_main.c` (our capture/AVI code) auto-merged |
| cgame | client-side hit feedback (`pp_hits.h`, `pp_hitcore.h`, `bg_hitbeep.h`, 20 tones, imported packs), ++ crosshairs (28 reticles), HUD fonts, a HUD draw cache, a shadow decal cache, a prediction cache, fast trace rejection, beam styles (`pp_beam*`), model colours/fullbright, hitboxes (`pp_box*`), mute options | `cg_draw.c` (Olympics HUD), `cg_players.c` (our occlusion and dead-body fade), `cg_weapons.c` (our LG fx styles), `cg_event.c` (gore), `cg_main.c` cvar ranges |
| ui | **Settings → ++** with Performance, Network, Players and Map & beam categories (`ui_pp*.h`); hit-beep search; font and crosshair choices in the existing tabs | `ui_settings.c` (our help pane, effects menu) |
| renderers (gl1, gl2, vk) | `pp_world.h` map styling (flat walls `pp_map`, custom fog `pp_fog`); `pp_mesh.h` MD3 lerp cache (`pp_meshCache`); `pp_shading.h` SIMD vertex lighting (gl1/vk only); font fallback | GL2 `tr_bsp.c`, `tr_surface.c` and `tr_model.c` auto-merged. Watch `RB_PPLerpMesh` (it replaces `LerpMeshVertexes`) against our TAA/motion vectors if `pp_meshCache 1` |
| content | `scripts/plusplus.shader`, `gfx/pp/*` reticles, `sound/feedback/pp/*.wav` | new files only |
| Linux packaging | `contrib/ioql` and `deps/ioql-headless` (§5), plus `make ioql` and `make ioql-test` | none; optional targets |
| tests | 15 C and shell tests (`tests/pp_*.c`, `plusplus_*.c`), run by `contrib/plusplus/test-linux.sh` (Linux: `-Wl,--gc-sections`) | On macOS with `-Wl,-dead_strip`, 14 of 15 pass on the merged tree. `plusplus_menu` fails to link the same way on plain upstream/main |

Every ++ cvar is off by default: `pp_predict`, `pp_hudCache`, `pp_shadowCache`, `pp_pacing`, `pp_map`, `pp_fog`, `pp_meshCache` and `pp_simd` are 0, and `pp_cross` and `pp_font` are "". Merging changes no default behaviour, Olympics included. The risk lies in the interactions listed in §2 when users turn options on.

## 4. `content/pak01`

`content/pak01` is the **source tree for `baseq3/pak01.pk3`**. `make release` zips it, as the trial build showed with `adding: luts/...`. It holds shaders, particle scripts (`scripts/particles/*.fx`), LUTs, gibs, fonts, emoji, menus, broadcast assets and sprites. It existed before the merge-base: 4,531 files at `f875d386`, 4,622 in fork-build and 4,890 in upstream.

Upstream's "360 files" in pak01 since the merge-base are nearly all **ours**, brought in by the PR #13 merge (`2339148f`). From fork-build's point of view, upstream adds only:

- 240 `menu/medals/*` animation frames (`56aabfb1`)
- 28 `gfx/pp/*` reticles, 3 `gfx/plusplus/*`, 20 `sound/feedback/pp/*.wav` and `scripts/plusplus.shader` (`31f04736`)
- `scripts/qz_frozen.shader` (Freeze Tag ice, `6823714d`)
- `scripts/ioql_lightning.shader` gains 159 lines of `…Faded` OSP shaders (`b3998b93`)
- LUT title casing (`d700b5ab`; keep ours)

Our newer pak01 content that upstream lacks (lamp insects, `gfx/openql`, plasma, misc, broadcast) is unaffected. It does change what we ship: pak01.pk3 grows by the medal frames, reticles and tones, about 1 MB.

## 5. `deps/ioql-headless`

**IOQL Headless 0.1.3** (MIT) is vendored C++ source for an **optional Linux x86-64 launcher** (`./ioql`). It runs the Quake Live Steam host in a separate process, with its own CPU affinity and niceness, and has a TUI for settings (`--settings`). It is built only by `make ioql` (`contrib/ioql/build.sh`, which checks sha256 pins and applies `frontend.patch`). The README says standalone and Windows release targets do not depend on it.

**It doesn't matter to us** unless we want to ship that Linux launcher. It is inert source: `make release` and our check never touch it. Titan (Linux) could try `make ioql-test` out of curiosity, but that is not needed for the sync.

## 6. Our PRs on Splicho/openql (#14–#29)

| PR | Title | GitHub state | Files | Files already identical in 2.3.0 | Conflicting files vs 2.3.0 | Status |
|---|---|---|---|---|---|---|
| #14 | fx for videofrags, demo tools, spectator views (head `openql-upstream:fork-build` `fe9fe70c`) | CONFLICTING | 302 | 91 | 17 | partly superseded: #13 (`b112843d`) is merged, about 50 commits remain on top |
| #15 | 01 Renderer and compatibility fixes | CONFLICTING | 21 | 0 | 3 | still relevant; needs a rebase |
| #16 | 02 Demo seeking and video capture | CONFLICTING | 30 | 0 | 3 | relevant; rebase |
| #17 | 03 Soft sprites and material loading | CONFLICTING | 16 | 0 | 9 | relevant; rebase |
| #18 | 04 Colour grading LUTs | CONFLICTING | 12 | 2 | 7 | **mostly superseded** (LUTs and `misc/luts` already upstream via #13) |
| #19 | 05 Effect lighting and dynamic shadows | CONFLICTING | 42 | 0 | 16 | partly superseded (`cg_lightfx` via #13) |
| #20 | 06 Particles and smoke | CONFLICTING | 81 | 28 | 25 | **largely superseded** (smoke and particles via #13) |
| #21 | 07 Screen-space lighting and TAA | CONFLICTING | 30 | 3 | 12 | partly (AO and SSR via #13; TAA/SSGI new) |
| #27 | 08 Map lighting, sun shafts, lens flare | CONFLICTING | 42 | 5 | 15 | partly (sun shafts via #13) |
| #28 | 09 Optional chipped brush edges | CONFLICTING | 16 | 0 | 4 | relevant (upstream has the FX-28 revert) |
| #22 | 10 Demo camera director | CONFLICTING | 37 | 0 | 6 | partly (`cg_director.c` via #13) |
| #23 | 11 Lava, heat haze, water caustics | CONFLICTING | 105 | 37 | 30 | **largely superseded** (lava and heat haze via #13; caustics new) |
| #24 | 12 Blood, wet surfaces, reflections | CONFLICTING | 145 | 72 | 45 | **largely superseded** (gore fluid and stains via #13) |
| #25 | 13 Weapon styles and impact effects | CONFLICTING | 153 | 27 | 39 | partly (eventfx and shockwave via #13) |
| #26 | 14 Local spectator views, auto exposure | CONFLICTING | 50 | 0 | 7 | relevant; rebase |
| #29 | 15 Dedicated server without a client, cl_guid, GL2 overbright | **MERGEABLE/CLEAN** (based on `c84d5782`) | 23 | 0 | 0 | relevant; already on 2.3.0 |

"Files already identical in 2.3.0" counts files where the branch and upstream/main have the same blob. "Conflicting files" comes from `git merge-tree upstream/main <branch>`. #15–#28 all branch from `f875d386` and repeat content that upstream already has through #13, which is why GitHub marks them DIRTY.

**What to do (later, not part of this task):** rebase review/01–14 onto `c84d5782` the way review/15 was. Each rebase drops whatever upstream already has. Several branches (#18, #20, #23, #24) should shrink to small deltas, or become "superseded by #13" and close. #14 is superseded as a vehicle and should close once the split lands.

**Leak guard:** #14's head is `j0n3/openql-upstream:fork-build` (`fe9fe70c`, no Olympics files). **Never push our fork-build (`j0n3/openql`) to `openql-upstream:fork-build`.** That would put the Olympics code into an open PR on Splicho.

## 7. Recommendation

**Merge `upstream/main` into fork-build now,** as a single merge commit. Reasons:

- Nearly all of the scary diff is our own code coming back. The real delta is about 11k lines, mostly additive header modules that are off by default.
- The conflicts are 37 small hunks, and every one has an obvious resolution (listed in §2). The merged tree builds, and the Olympics regressions pass.
- Cherry-picking is worse. Most valuable fixes (Freeze Tag crash, LG opacity, round crosshair) depend on the PP files, and the version bumps chain. Cherry-picks would also leave us permanently "behind" in `git cherry`, and every later sync would hit the same conflicts again. A merge records the resolution once.
- Waiting gains nothing. Upstream is moving: five previews in eleven days. The PR split (#15–#28) has to rebase onto 2.3.0 anyway.

### Step-by-step plan

1. On a branch from fork-build (for example `sync/upstream-2.3.0`): `git fetch upstream && git merge --no-ff upstream/main`.
2. Resolve as in §2: about 20 minutes. Set `REF_API_VERSION` to 17; combine `cg_draw.c` (Olympics before `CG_PPReplayHud`), `cg_players.c`, `cg_event.c`, `cg_weapons.c` (remove the duplicate `int anim`), `ui_settings.c`, `common.c` and `.gitignore`; take ours for the fx timers, `tr_smoke.c`, LUTs, `make_luts.py`, `cl_update.c` and `tests/gl2_hud_batch.py`.
3. Decide on the version watermark. The trial took upstream's removal. If we want our build stamp, re-add it behind a cvar in our own code.
4. Small follow-ups in the same branch, about 1–2 hours:
   - In `CG_DeadBodyDarkenFrac`, return 1 for `PW_FREEZE`, or check that frozen players look right.
   - Honour PP `hide` in our fx LG path.
   - Make `pp_predict` drop its cache in Olympics, or key it on `cgs.olympicsPhysics`.
   - Add our post-`b112843d` source files to `misc/msvc/*.vcxproj` if Windows builds matter.
5. Build on macOS (`make release`) and on Titan (Linux, plus `bash contrib/plusplus/test-linux.sh`). Optionally do a Windows build through upstream's CI workflow on a fork branch.
6. Verdict: `timeout 2400 misc/olympics/check.sh` must end with `OLYMPICS CHECK OK`.
7. Manual pass, about 1 hour: a demo capture with fx on (pacing off and on); the Olympics HUD and scoreboard with `pp_hudCache 1`; LG styles 15+ with `cg_enemyLightningOpacity`; the ++ menu opens; Freeze Tag on a bot match.
8. Merge the sync branch into fork-build and push to `origin` (`j0n3/openql`) only.

**Effort:** about 0.5–1 day. That is 1–2 h for the merge and follow-ups, about 40 min per Olympics check run, and the manual checks. Rebasing the review PRs (#15–#28) onto 2.3.0 is a separate job of about 1–2 days.

### Risks

| Risk | Likelihood | Mitigation |
|---|---|---|
| `REF_API_VERSION` collision or wrong struct order (mixed renderer and client builds) | low if bumped to 17 | always ship renderer and client together |
| PP frame pacing interferes with capture or timing (`com_frameTimeLog`, director) | low (off by default, off in demos and recordings) | step 7 capture check |
| PP caches (HUD, prediction, shadows) show stale Olympics state when enabled | medium when enabled | step 4 guards |
| Freeze Tag colour path with our FX-55 fade | low | step 4 |
| Upstream later edits to our #13 files (they now co-own them) cause conflicts in every sync | medium, ongoing | sync often; land the review PRs so our changes become upstream's |
| Olympics leaking to Splicho | only via a wrong push | push only to `origin`; never to `openql-upstream:fork-build` or a review branch |
| macOS bundle: `94ff4021` stages `libSDL3.0.dylib` into the app. Our macOS build already links SDL3 (Homebrew `libSDL3.0.dylib`), so the app bundle must carry it | low | check `make-macosx-app.sh` output once |
| pak01 size, plus 240 medal frames | negligible | — |

## Appendix: how this was measured

- `git log`/`git cherry -v HEAD upstream/main`, and `git merge-tree --write-tree --merge-base=C^ HEAD C` for each commit.
- The trial merge in the analysis worktree: conflicts resolved by hand, `make release` (macOS arm64, exit 0), the ++ unit tests built with clang and `-Wl,-dead_strip`, `misc/olympics/check.sh` (every stage passed; the last two were re-run separately after the 30-min tool limit), then `git merge --abort`. fork-build was not modified.
- PR states from `gh pr view <n> -R Splicho/openql`. Branch overlap: the review branches were fetched from `j0n3/openql-upstream` into `refs/remotes/ouq/*`, then compared with `git merge-tree` and blob equality.

## 8. The merge as done

Branch `t3/merge-upstream-splicho-2-3-0-into-fork`, from fork-build `92eac4db`, merging `upstream/main` `c84d5782`. Nothing pushed; fork-build itself is untouched until the branch is merged into it.

| Commit | What |
|---|---|
| `1aed3ab0` | Merge upstream 2.3.0 (`git merge --no-ff upstream/main`) |
| `9e2786bd` | Follow-up (b): Freeze Tag colour skips the FX-55 fade |
| `302556fb` | Follow-up (a): ++ hide options hide our LG fx styles 15+ |
| `0df2efbd` | Follow-up (c): ++ prediction cache off in Olympics, dropped on a pmove settings change |
| `45be338c` | Follow-up (d): ++ HUD cache off in Olympics |
| `9370ca7b` | this report, a BACKLOG note |

### Conflicts

The real merge hit the same 27 files and 37 hunks as the trial, and each was resolved as in §2. Where the trial left a choice open, or the real merge differed:

- **Version watermark: removed, as upstream did** (the user's decision). `CG_DrawVersion` is gone from `cg_draw.c`. The rest of `38f9d905` (the `cg_drawVersion` cvar in `cg_main.c` and `cg_local.h`, and its help line in `cvar_help.c`) auto-merged. `git grep drawVersion` finds only upstream's release note. The client still sets the `ioql_build` cvar (read only, visible in the console), but nothing draws it now.
- **Fx files taken as ours whole** (`tr_smoke.c`, `cg_ambient.c`, `cg_eventfx.c`, `cg_gorefluid.c`, `cg_lavafx.c`): upstream's only changes to them since the merge-base are `6fa0a6eb` (the Windows timer and `near` fixes, which we already fixed our own way) and `d700b5ab` (header casing). Nothing else from upstream was lost.
- **`cg_players.c` shadow:** our `CG_PlayerOccluded` early-out comes first, then the ++ shadow cache. An occluded player never touches the cache.
- **`cg_weapons.c`:** after the merge, `CG_LightningBolt` declares `int anim, style, fxStyle; float opacity; qboolean hide;`. No duplicate `anim` arose in the real merge.
- **`REF_API_VERSION` = 17.** Each of `renderergl1`, `renderergl2` and `renderervk` (`GetRefAPI`) and the client (`cl_main.c`) compares against the macro in `tr_public.h`, so they all agree by construction. Ship client and renderers together.

### Follow-ups

- **(a) LG hide options.** `CG_LightningBolt` already computed `hide` (`pp_beam 1`, `pp_beam` with `pp_beamOpacity 0`, and `pp_hideBeams` for other players' beams), but our fx path (`CG_LightningFxStyle() >= 0`) jumped past it. That path now draws `CG_LightningFx` only when `!hide`. The impact model after `impact:` still follows `cg_lightningImpact`, as on the classic shaft. `pp_hideLG` hides the gun model, not the beam, so it already worked for every style.
- **(b) Freeze Tag colour.** `CG_DeadBodyDarkenFrac` returns 1 for `PW_FREEZE`. A frozen player turns `cg_deadBodyColor` at once instead of going through the death-animation fade. The merge had already widened the condition in `CG_PlayerTeamSkins` to `PW_FREEZE`.
- **(c) Prediction cache.** `pp_predict` is never used while `cgs.olympics` is set. Olympics events switch physics during a match: `oly_physics` writes the `pmove_*` cvars, which reach the client through `CS_PMOVEINFO`. Separately, `CG_ParsePmoveParams` now calls `CG_PPPredictionReset()`, so on any server a change of movement settings drops a cached result. This keeps out of `bg_pmove.c` and the Olympics physics files that O-44b is reworking.
- **(d) HUD cache.** `CG_PaintHudMenus` calls `CG_OlympicsHudItems()` before `CG_PPReplayHud()` (merge resolution). `CG_PPReplayHud` now also bails out, and resets the cache, while `cgs.olympics` is set, because its key holds no Olympics state. The Olympics box (`CG_DrawOlympicsHud`) is drawn after the HUD menus, outside any recording, so it is never cached.

### Checks

- `make release` on macOS arm64: exit 0, after the merge and again after each follow-up.
- ++ unit tests on macOS, built with clang and `-Wl,-dead_strip` instead of `--gc-sections`: **14 of 15 pass.** They are `pp_timing`, `pp_wait`, `pp_stats`, `pp_ports`, `pp_hitgain`, `pp_pause`, `plusplus_fonts`, `pp_hits`, `pp_visuals`, `pp_renderer_{vk,gl1,gl2}`, `plusplus_practice.sh` and `pp_pure.sh` (the last run through a copy with the macOS linker flag). `plusplus_menu` fails to link with `_trap_Cvar_Register` undefined, and plain `upstream/main` fails in exactly the same way on macOS. `tests/renderer_sort_regression.py` passes.
- `timeout 2400 misc/olympics/check.sh`, run on fork-build after this branch and O-44b were merged together (see the merge commit).
- `timeout 2400 misc/olympics/check.sh` on this branch alone (`45be338c`, before O-44b), one uninterrupted run: **`OLYMPICS CHECK OK`, exit 0**. Every stage ran: game modules, the records, HUD, guid, overbright, dst alpha, SSGI and flood/respawn regressions, the stadium map with bots, SIGTERM/SIGINT, the smoke (662 s: 43 events, 5 rounds, 35 stations), the VQ3 smoke (680 s), the smoke without stations, smoke-can-fail, the Steam-config smoke (463 s) and the bad-Steam-config smoke.

### Still to do (not in this branch)

- The manual pass from §7 step 7: a capture with `pp_pacing` 0 and 1; LG styles 15+ with `pp_hideBeams` and `cg_enemyLightningOpacity`; the ++ menu; Freeze Tag with bots.
- A Titan (Linux) build plus `contrib/plusplus/test-linux.sh`. Optionally a Windows build; our fx files added since `b112843d` are still missing from `misc/msvc/*.vcxproj`.
- Rebase the review PRs (#15–#28) onto 2.3.0 (§6).
