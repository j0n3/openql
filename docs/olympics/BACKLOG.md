# Olympics backlog

Verdict for every task: `misc/olympics/check.sh`. It builds the game modules, runs the records regression and builds the map; it must end with `OLYMPICS CHECK OK`. The base branch is `fork-build` (the mode landed there at 957965b0).

Status: `backlog` → `doing` → `done`. Update this file when a task changes state.

## O-01 Long jump: show the jump distances — done (1c12a084)

The user, about the long jump: "en el salto de longitud deberían salir las distancias de los saltos". Today a valid jump only gives a centreprint to the jumper (`OLY_RecordMark`), and a foul says why but not how far.

- **Everyone sees each jump.** Print one line per attempt to all players, e.g. `Name  7.42 m` or `Name  foul (landed before the line)`. Do it for longjump and padjump.
- **The jumper sees the distance even on fouls,** wherever a distance can be measured: landed outside the pit, too long in the air.
- **The landing spot is marked in the world,** like a real long jump. A temporary entity at the landing point stays until that player's next attempt or for a few seconds. Use a stock model or sprite (for example a flag or an item model with no pickup); the player must not be able to touch it.
- **The pits get distance lines** in `misc/olympics/stadium/gen_stadium.py`: a thin white line across the pit every metre (32 u) from the take-off line, and a wider one every 5 m. They are flush with the sand, made like the existing board strips.
- **Proof:** the regression or a new test covers whatever pure function you add, for example formatting a distance. The map builds, and the plan shows the lines.

Files: `code/game/g_gametype_olympics.c` (longjump frame and result), `misc/olympics/stadium/gen_stadium.py` (pit lines only).

## O-05 Solo play against your own personal bests — done (1c12a084)

The user: "aunque esté yo solo, quiero poder jugar. Solo competiré contra mis personal best". One player alone on the server must be able to play every event, round after round.

- **Rounds start and run with one player.** Find whatever needs a second player or holds the round back: race warmup or "match will begin when more players join", `g_minPlayers` or similar, format minimums for heats or elimination. Elimination (icefall) and heats with a single player still run; the player plays alone against the clock or the PB.
- **The PB is the opponent.** On every mark show the player's PB for the event and the difference (`7.42 m  PB 7.10 m  +0.32`), and `NEW PB` when it is beaten. Show the PB at the intro, too: "Your PB: 7.10 m".
- **Saving.** A solo PB is saved as now (PBs never needed 2 players; medals need `oly_minMedalPlayers`). Check this holds and that a local player with no Steam ID gets PBs in the unverified store.
- **Proof:** extend `tests/olympics_records_regression.c` for any records logic you touch.

Files: game side (`code/game/g_gametype_olympics.c`, `g_main.c` and the race warmup if that is where the hold is). Same agent as O-01, because it is the same file.

## O-02 Hide the race HUD in Olympics rounds — done (3efe0f31)

During an Olympics round the race HUD still shows messages that mean nothing here:
- "The match will begin when more players join";
- "Press MOUSE3 to respawn" / "Bind 'kill' to respawn" (`code/cgame/cg_newdraw.c` around line 2145);
- the "LAST TIME" / "CURRENT RUN" box (`cg_newdraw.c` around line 2156).

Hide them when Olympics is on. Olympics HUD text (centreprints) stays.

The cgame has to learn that Olympics is on. Prefer something the server already sends (a serverinfo cvar such as `oly_enable`). Do not change game code: O-01 and O-05 own it. If the cgame cannot know without a game change, stop and report what is needed.

Files: `code/cgame/*` only.

## O-03 Headless smoke test of the mode — done (e135beee)

`check.sh` builds and runs a unit test, but never loads the map in the engine. Add a smoke step:
- start the engine headless (`com_headless 1` worked on Linux; check macOS, or a dedicated server binary if the Makefile builds one) with `oly_enable 1`;
- run `devmap oly_stadium race`;
- check the console shows `olympics: 7 stations` and `olympics: enabled`;
- step through every event with `oly_event <name>`, checking that none prints an error or crashes;
- quit within a time limit.

It must not open a window on the user's machine and must not write into the user's game home (use a temporary `fs_homepath`). Wire it into `misc/olympics/check.sh` behind `SKIP_SMOKE=1`.

**Proof:** break something on purpose (an unknown station file, a bad event name) and see the step go red.

Files: `misc/olympics/check.sh`, new files under `misc/olympics/` or `tests/`.

## O-04 Bots: navigation file for oly_stadium — done (2c6c32b2)

The map has no `.aas`, so there are no bots. Find or build a bspc (q3map2 does not make AAS). Add `bspc -bsp2aas` to `build_stadium.sh` and pack `maps/oly_stadium.aas`. Check that `addbot` works on the map.

## O-06 Ready prompt and race scoreboard in Olympics — done (b9dcdfbf)

Found by O-02. With two or more players, the cgame still shows "Press F3 to ready yourself" (end of `CG_DrawWarmup`, `cg_draw.c`). The race scoreboard `score_menu_race` (race times columns) is unchanged. Decide whether ready-up means anything on an Olympics server. If it does not, hide the prompt. Also consider an Olympics scoreboard that shows the round's marks.

## O-07 Client sends cl_guid — done

Found by O-05. The game keys players with no Steam ID by `cl_guid` (32 hex digits) and stores their marks under `olympics/unverified/guid/`. OpenQL's client never sends `cl_guid` (grep in `code/client`, `code/qcommon` and `code/server`), so today those players get no PBs. Make the client send a stable per-install `cl_guid` in its userinfo, as ioq3 does (derived from the qkey file). Check that `OLY_GuidValid` accepts it.

## O-08 Warn when the map has no station file — done (e50f6b98)

Found by O-03. With no `olympics/maps/<map>.json` the mode still says "enabled" and prints nothing about stations. Print `olympics: no station file olympics/maps/<map>.json, 0 stations`, and make the smoke step expect it on a map without stations.

## O-09 Smoke test through a whole round — done (e50f6b98)

Found by O-03. The smoke test only reaches each intro, because no client connects. Step through practice, active and podium (`oly_next`, if it exists, or short `oly_*Time` cvars), and once O-04 has an `.aas`, connect a bot so marks are recorded.

## O-10 Dedicated server noise — done (e50f6b98)

Found by O-03. Every dedicated start prints `rotation file not found: mappool.txt` and `file not found: access.txt`, and each intro appears twice on the console (log line plus broadcast). Ship defaults or quiet these when Olympics is on.

## O-11 Small server polish — done (ea21ebee)

Found by O-08..O-10:
- On a dedicated console, the results still appear twice (the `Olympics: results` log line plus the broadcast). Send them per client, as the intro is.
- `oly_next` only acts on the next server frame, so two quick calls can skip a phase. Change the phase inside the command.
- Optional: a `SMOKE_EXPECT_FAIL` mode, so the check proves that the smoke test can fail.

## O-12 Ready-up must not restart the map; publish the current event — done

Found by O-06. Under Olympics the race warmup still runs. With `g_doWarmup 1`, once two or more players are all ready, `CheckWarmupAndForfeit` (`g_main.c`) counts down and runs `map_restart`. That ends the current round with no medals (`OLY_Shutdown`) and clears all round state (`OLY_Init`). A normal timed match then runs, and at its intermission the Olympics rounds stop.
- When Olympics is on, the warmup never ends that way: either `CheckWarmupConditions` skips it, or `OLY_Init` forces `g_doWarmup 0` and restores it on shutdown, as is done for `pmove_noPlayerClip`.
- `Cmd_Ready_f` answers "no ready-up in Olympics", because stock QL clients can still ready up.
- Also check the timed match: `timelimit` or `fraglimit` must not send an Olympics server to intermission.
- Publish the current event for clients in one serverinfo or configstring key, `oly_cur` = `event\unit\decimals\higherIsBetter\phase`. The cgame then shows "8.12 m" with the event's decimals and a header with the event title (`CG_OlympicsFormatMark` in `cg_olympics.h`).
- **Proof:** a smoke run with two bots (`SMOKE_BOT`) that ready up must not restart the map.

## O-13 Bots play the Olympics — done (997ff31a)

A scripted pilot (`OLY_BotCommand`, cvar `oly_botPilot`) runs the long jump, time trial and sprint under the players' rules. Bots are ranked with a "(bot)" tag, but they never save records or PBs, never take medals and don't count toward `oly_minMedalPlayers`. The follow-ups (hurdles, jump pad, long jump without a station, take-off error by skill) are O-22.

Found by O-04. Bots stand still in race and Olympics: there are no items and no enemies. Give them a goal in Olympics: walk to the station start, wait for Ready and run the event. Long jump and sprint first. Then a smoke round with a bot can check that a mark is recorded (`Olympics: results …, 1 players`).

## O-14 Checks with bots and the .aas on by default — done

Found by O-04 and O-11.
- `check.sh` should run `SMOKE_BOT` whenever the pk3 has an `.aas`, and use the mbspc in netradiant-custom by default.
- Move the remaining broadcast `PrintMsg(NULL, …)` messages to log line plus per-client chat: "N seconds left", "X is out", "New server record", the per-mark lines and the heat-restart notice. Add smoke checks once bots play (O-13).
- Build mbspc on Titan (Linux), so the pk3 there ships with the `.aas`.

What was done (second bullet), and what turned out different from the description:
- Each message now goes to `OLY_ChatLines` (chat to each client, moved up next to `OLY_Print`) and has its own log line: `Olympics: mark|foul <event> <phase> <score|-> <name>[: reason]`, `Olympics: left <event> <seconds>`, `Olympics: out <event> <n> left <name>`, `Olympics: record <key> verified|unverified <score> <name>`, `Olympics: heat again <event> <heat>`. The README lists them.
- The heat-restart notice was a `trap_SendServerCommand(-1, "print …")`, not a `PrintMsg(NULL, …)`; it is moved too. The centre prints (`cp`) stay broadcast: the server does not echo those.
- `OLY_ChatLines` copies its text first. `PrintMsg` calls `va()`, which has two buffers, so a `va()` string passed in was overwritten from the second client on. The "ended with no valid marks" line already did that.
- smoke.sh reads the bots' marks from the `Olympics: mark` line, not the broadcast; it fails on any of these messages broadcast (red before the change: `broadcast: print "Sarge^7  ^36.68 m^7"`); and in a 40 s long jump it waits for `Olympics: left longjump 30`.
- Bots can't make the other three: they never set records (and the smoke's `devmap` turns cheats on, so nobody saves marks); in icefall they spawn on the fixed middle platform and stand still, so nobody is out; and a heat is only run again after a pause, which `G_CommandPhaseAllowed` refuses while Olympics stays in the warmup. So check.sh greps the Olympics code for any broadcast print instead.

What was done (third bullet):
- netradiant-custom (commit 8216133) cloned into `~/src/other/netradiant-custom` on Titan and built with `make -j16 DEPENDENCIES_CHECK=off ASSIMP_INTERNAL=yes binaries-mbspc binaries-q3map2`: the dependency check fails on Qt (only the editor needs it) and there is no system assimp, so q3map2 links the bundled `install/libassimp_.so`. No source change was needed; the build_stadium.sh header has the command.
- `build_stadium.sh /tmp/oly-stadium-titan` finds both tools in `install/` by default and builds the pk3 with `maps/oly_stadium.aas` in 3.5 min. Same file list as the Mac-built pk3 (b4e2d699); BSP 6568040 bytes (Mac 6567436), AAS 2412680 (Mac 2396964).
- `SMOKE_BOT=1 misc/olympics/smoke.sh /tmp/oly-stadium-titan/oly_stadium.pk3`: SMOKE OK, the bots long jump, sprint, run the hurdles and the jump pad long jump, and walk through 14 AAS areas.

## O-15 A map on the command line must win over serverstartup — done (60e0a379)

Found on Titan. With the Steam Quake Live install as basepath, its `server.cfg` sets `serverstartup "startRandomMap"`. A dedicated server started with `+devmap oly_stadium race` loads the map, then `common.c` (about line 2222) runs `serverstartup` and jumps to a random non-race map, which turns Olympics off. `smoke.sh` never sees this, because it clears the Steam path. When the command line already loads a map (`map`, `devmap`, `spmap`, ...), `serverstartup` must not run. Make the smoke test cover this with a `server.cfg` that sets `serverstartup` in its temp home.

## O-16 Landing flag and chat length — done

Found on Titan (V-05).
- The landing flag (`models/flag3/r_flag3.md3`) is flat and translucent. Facing sideways, it disappears edge-on from the runway, which is the jumper's view. Turn it to face the runway (yaw + 90), or use a solid model that reads from every side.
- The intro chat block is too long. Only the last 3 lines stay on screen, and with `con_notifytime 2` everything is gone in 2 s. Keep it to at most 3 chat lines: a short rules line, the format line and the PBs line. Leave the long rules to the centreprint.

## O-17 Smoke test against the real Steam QL config — done (on this Mac the Steam path has no server configs; run it on Titan)

Found by O-15. Run the smoke test once without clearing `fs_steampath`, so the real Steam install's `server.cfg` and other configs apply, and catch surprises like `serverstartup` (mappool, `g_gametype`, `sv_hostname`). Also decide whether a map loaded by a cfg that the command line execs (`+exec foo.cfg`) should skip `serverstartup` too.

## O-18 Flags and HUD details — done (needs eyes on Titan: flags, HUD line, loading screen)

- smoke.sh on Linux: with QL_BASEPATH set to the Steam folder, the engine never finds iobin.pk3. Only macOS searches the binary's folder (`files.c:2826` fs_apppath). Stage a base dir (pak00 plus iobin) in smoke.sh, or add the build dir to the search path, and give smoke.sh and check.sh a Linux default QL_BASEPATH.

Found by O-12+O-16.
- The station marker flags (`d_flag3`, start and line) are edge-on from the runway, like the landing flag was. Turn them to face the runway too.
- The landing flag is still translucent. Ship an opaque flag shader of our own in the map pk3 (gen_stadium.py SHADERS), and have the game use it.
- The loading screen (`cg_info.c`) still says "Race". Say "Olympics" when `oly_enable` is set.
- Show `oly_cur` (event title and phase) on the HUD as well, not only on the scoreboard.
- A smoke check that `g_gameState` stays `PRE_GAME` under Olympics, which stands in for a timelimit test.
- The smoke test should exercise `oly_playlist`: `oly_next` from idle must start the next event of the playlist.

What was done, and what turned out different from the description:
- smoke.sh stages a temporary basepath (links to the install's `baseq3` and the build's `iobin.pk3`): the engine takes `iobin.pk3` only from `fs_basepath`, or on macOS from the binary's folder. Checked with `fs_apppath ""` on macOS. smoke.sh, check.sh and build_stadium.sh default `QL_BASEPATH` to `~/.steam/steam/steamapps/common/Quake Live` off macOS. Not run on a Linux machine.
- The station markers were not simply edge-on: our cgame draws `d_flag3` in race as a checkpoint flag (`cg_ents.c` CG_General), so it spun with the item rotation, bobbed, sat on a pedestal and hid while a race timer ran. Its tint stage is `rgbgen entity` with no colour, so only the outline showed. The game now tags its flags in `generic1` (`OLY_FLAG_*`, `bg_public.h`); the cgame draws tagged flags at their own yaw (turned 90° like the landing flag, `OLY_FlagYaw`), white, with no pedestal.
- The landing flag is tagged `OLY_FLAG_OPAQUE`: the cgame draws it with `textures/oly/flag_red` (`OLY_FLAG_SHADER`), a solid red card with the stock outline on top, shipped in the stadium pk3 from gen_stadium.py `SHADERS`. On maps without it `trap_R_RegisterShader` returns 0 and the stock shader stays. check.sh checks the pk3 has the shader.
- Loading screen: "Olympics" (`CG_OlympicsGametypeName`). HUD: one small line at the top centre, "Long jump - practice" (`CG_OlympicsHudLine`), not between rounds or with the scoreboard up.
- smoke.sh checks `g_gameState` is `PRE_GAME` at the start, after the rounds, after the playlist step and after ready-up with bots, and that `oly_next` on an idle round starts the playlist's events in turn (`strafe rjhigh`).

## R-02 opengl2 sky twice as bright as opengl1 — done (V-12 on Titan: sky matches, 92,126,190 on both)

Found by V-11 after R-01. In every post-processing setup and window mode, the opengl2 sky renders twice as bright and washes out to white. Runway view: 92,126,190 on opengl1, 183,254,255 on opengl2. Overview: 168,193,229 against 255,255,255. Likely cause: the opengl2 sky (or skybox shader stages) doesn't scale by `tr.identityLight` like other surfaces, so R-01's final ×2^bits blit doubles it. Before R-01 the bits were 0 there, which hid this. Compare with opengl1 `RB_DrawSun` and `DrawSkyBox` / `RB_StageIteratorSky`. The opengl2 roof girders are also about 15% darker than on opengl1; look at that too.
- **Proof:** same `setviewpos` on oly_stadium and a stock map with a skybox, gl1 vs gl2 sky pixels within a few units, with post-processing off and on. That's Titan work.
- **Cause, confirmed in code:** opengl2 `DrawSkySide` (`code/renderergl2/tr_sky.c`) drew the skybox with a base colour of 1.0. opengl1 draws it at `tr.identityLight` (`qglColor4f` in `RB_StageIteratorSky`, `renderergl1/tr_sky.c`), and so does vulkan. The opengl2 sky was 2^bits too bright whenever the bits were kept. That includes colour correction on, before R-01 too, through the old `MAX(2*r_overBrightBits,1)` scale. R-01 made it show with post-processing off as well. Fixed by using `tr.identityLight`, which comes from `R_OverbrightIdentityLight` in `tr_overbright.h` for all three renderers. `tests/renderer_overbright_regression.c` checks that skybox × screen = 1 in every combination (it fails with `-DR02_OLD_LOGIC`), and `check.sh` checks that `DrawSkySide` keeps using `tr.identityLight`. The sun and the cloud layers go through their shader stages, as in opengl1, and their colours already agreed.
- **Girders, not fixed (a different class):** the ribs and stays are `base_support/support1shiny` (`T["tower"]` in `gen_stadium.py`). It has three stages, all `rgbGen identity`: `tinfx` with `tcGen environment`, the texture with `blendfunc blend`, and `$lightmap` with `blendfunc GL_DST_COLOR GL_ONE_MINUS_DST_ALPHA`. The result is colour = dst × (lightmap + 1 − dstAlpha), so it depends on the framebuffer alpha the first two stages leave. That blend also keeps opengl2 from collapsing the shader into lightall, so it runs as three generic stages. The colour paths match opengl1: identity is 1.0 in both, and the environment texture coordinates use the same formula. So the likely cause is the destination alpha, or opengl2's baked light extras on lightmap stages (`RB_BakedLightStage`: `r_ao`, `r_contactShadows`, both 0 by default). Titan check: gl1 vs gl2 on a girder with `r_lightmap 1`, then on gl2 with `r_ao 0` and `r_contactShadows 0`.

## O-20 Dark outline on the white station flags — done (V-13 on Titan: white body 235 with outline 54, red 217,18,13 with outline 246,200,198; same on gl1/gl2 and overbright 0/1)

V-12: the `flag_white` station flags render flat white with no outline on both renderers. The red landing flag clips its red (255,34,25). `rgbGen const` is not scaled by identityLight, so ×2^bits doubles it.

- **Cause, from the code and the pak:** both renderers hand `rgbGen const` and `rgbGen identity` to the stage as is (gl1 `ComputeColors`, gl2 `ComputeShaderColors`, `tr_shade.c`), while the screen is the framebuffer ×2^bits. The white body (0.92) is 1.84 on screen. The outline image, `models/flag3/flag3` (only `flag3.png` in pak00), has alpha of at most 132/255 (0.52). So `blendFunc blend` of 0.15 over 0.92 leaves 0.52×0.15 + 0.48×0.92 = 0.52 in the framebuffer, ×2 = 1.0: clipped white, no outline. Alpha was not the problem: `rgbGen const` keeps `AGEN_IDENTITY` (alpha 1), and no stages are collapsed (gl1 `collapse[]` has the blend case under `#if 0`; gl2 makes each colour stage its own lightall stage). The red body: 0.85,0.07,0.05 ×2 = 255,36,26, what Titan saw.
- **Fix (gen_stadium.py `FLAG_BODIES`, `SHADERS`):** the bodies are 8×8 TGAs of our own (`textures/oly/flag_red_body.tga` 217,18,13 and `flag_white_body.tga` 235,235,235), drawn with `rgbGen identityLighting`. That is ×1/2^bits, so they reach the screen at the texel colour whatever the bits are. Each outline is drawn twice, which leaves 0.48² = 23% of the body under the centre of the line. Red: white `blend` with `identityLighting`, about 245,197,193. White: `GL_ZERO GL_ONE_MINUS_SRC_ALPHA`, about 53 grey. The shader names are the same, so on maps without them the game still falls back to the stock flag. build_stadium.sh packs `textures/oly/*.tga`. check.sh checks that every `textures/oly` image the shaders use is in the pk3, and that no flag shader uses `rgbGen const`.
- **Titan check:** at the defaults (`r_overBrightBits 1`, `r_mapOverBrightBits 2`), on gl1 and gl2, face-on: the station flag body is about 235,235,235 with a dark grey outline (about 50-60 at the centre of the line), and the landing flag body is about 217,18,13 (not 255,…) with a pale pink-white outline. Then `r_overBrightBits 0` with `vid_restart`: the same pixels.

## O-22 Bot pilots for more events — done

From O-13's follow-ups: pilots for the hurdles (time the jumps from the hurdle positions) and the jump-pad long jump (run onto the pad, no jump), a long-jump pilot for maps without a station, and random take-off error by bot skill so marks vary.

What was done, and what turned out different from the description:
- **Hurdles:** the hurdle positions are not in the station file (only start, finish and width), and the map was left alone. The pilot finds the next hurdle itself: a trace with the player's box from above step height (`OLY_BotHurdleAhead`) gives the distance to it. `OLY_BotHurdleJumpNow` jumps on the frame nearest the point where the top of the jump (time `OLY_BOT_JUMP_VEL / gravity`) lands over the bar. This works on any map with hurdles. A cleared hurdle costs no speed, so the time doesn't vary: 9.796 s for both bots (the sprint from GO is 10.174 s). The hurdles already spawn 48 u behind the start (`spawnBack`), so the pilot reuses the time trial's `OLY_BotRun`.
- **Jump pad long jump:** the long jump pilot with no jump. It runs onto the pad, and the pad throws it into the pit. With no air strafe the mark is always 56.09 m.
- **Long jump without a station:** the event measures from the take-off to the landing, which must be at the same height. The run-up from arming can't go past `oly_runUp`, and the take-off frame's move counts too, so `OLY_BotRunUpJumpNow` jumps a frame earlier than at a line. The spawns face the lobby's edge, with grass 8 u lower past it, so the bot looks around in 16 directions (`OLY_BotAimRunUp`, `OLY_BotClearAhead`). It needs a clear box above step height and floor at its own height every 16 u. It takes the run-up that fits (`OLY_BotRunUpFor`). With no room it goes back to a spawn. Taking off early doesn't change a mark measured from the take-off, so both bots get 7.17 m.
- **Skill:** `OLY_BotSkillError` gives the full error at skill 1 and a fifth of it at skill 5, scaled by the new cvar `oly_botError` (1 by default; 0 makes every bot perfect). The bot's skill comes from `BotGetSkill`. Long jump error is early only, up to 64 u (2 m), so bots never foul. The hurdles' error goes either way, up to 24 u, which still clears at every speed from 250 to 330 u/s and with chain-jump velocities up to 400. The take-off moves in whole server frames (16 u at 20 fps), so the marks come in steps: 6.68, 6.43, 5.68, 5.18 m and so on.
- **Tests:** `TestBotPilots` in `tests/olympics_records_regression.c` covers skill error, and the long jump with error (never past the line, never more than the error plus three frames early). It checks hurdles from every frame phase, speed, error and jump velocity against a model of the flight; a 60 u error fails it. It also covers the run-up without a station, with acceleration from standing, and `OLY_BotRunUpFor`.
- **smoke.sh:**
  - After the first long jump, it waits until the bots have two different marks and checks that all marks are 4-7.5 m.
  - A hurdles round waits for both bots' times and checks 9-13 s.
  - A jump pad round waits for a mark from each bot and checks 40-80 m.
  - With `SMOKE_STATIONS=0` and bots (check.sh now passes `SMOKE_BOT` there), the bots long jump with no station: a mark from each, 4-7.5 m.

  Red before the code: "the bots' long jump marks are all the same", "no hurdles time from each bot after 30s (O-22)", "no jump pad long jump mark from the bots (O-22)" and "no long jump mark from the bots without a station (O-22)". Green after.

## O-21 Bot that times out under bot_pause never jumps again — done

V-13 on Titan: `bot_pause 1` got Sarge dropped ("Sarge timed out"). A bot re-added on the same map then never jumped in the long jump, and reloading the map fixed it. Probably the O-13 pilot or the Olympics client state (`olyClients[]`, `stillSince`, the attempt state) isn't reset for a reused client slot. Reproduce it in smoke.sh: kick a bot, addbot again, wait for a long jump mark.

What was done, and what turned out different from the description:
- The slot state was not the cause. `OLY_ClientDisconnect` clears `olyClients[]` and unlinks the round entry, and it runs on a timeout and a kick alike (and on "Forcing disconnect on active client" when `addbot` reuses a slot). A bot kicked or timed out and added again before the next round jumps normally.
- The cause: a bot connects as a spectator and its AI joins the game a few seconds later. Added again during the long jump competition, it joined a round under way, and `OLY_ClientBegin` turned everyone who does that into a spectator until the next event, in every format. The README already said only heats and eliminations do that. Now a player who joins during a free-format competition plays at once; heats and eliminations still wait for the next event. This applies to people too.
- Why `bot_pause` drops bots: a paused bot AI reads no server commands, and `SV_BotGetConsoleMessage` is what keeps a bot's `lastPacketTime` fresh, so it times out after `sv_timeout`.
- smoke.sh (SMOKE_BOT): in a long jump under way, `sv_timeout 2` and `bot_pause 1` time both bots out; Sarge is added again into the same round and must make a mark. Red before the fix ("no long jump mark from Sarge, timed out and added again into the round (O-21)"), green after.

## R-06 stadium grey and flat under preset-competitive — done

The user plays with the nightly's `preset_competitive`. Under it the stadium's flags and coloured floors (track, lanes, paint, pads, slide lap) look grey, with no detail.

What the preset sets (on Titan, `~/Games/openql-nightly/home/baseq3`, generated by `home/presets-src/genpresets.py`, not in the repo): `preset-competitive.cfg` only sets `cg_lightFxRail 0.72`, `cg_lightFxRailBeam 0` and runs `profile-competitive.cfg` (every opengl2 material map off). Everything else comes from the Steam `j.cfg` it keeps: `cl_renderer opengl1`, **`r_picmip 10`**, **`r_vertexLight 1`**, `r_mapOverBrightBits 1`, `r_overBrightBits 1`, `r_fastSky 1`, `r_dynamicLight 0`, `r_roundImagesDown 1`, `r_simpleMipMaps 1`, `r_textureMode GL_LINEAR_MIPMAP_LINEAR`, `r_detailtextures 0`, `r_greyscale 0`, `r_mapGreyScale 0`, `r_gamma 1`, `r_intensity 1`. No grey or desaturation cvar is involved.

Cause (from the renderer code, the same in opengl1 and opengl2; both settings are standard Quake III behaviour):
- **`r_vertexLight 1` turns every tinted surface grey.** The coloured surfaces were the stock `textures/ct_cure/white.tga` tinted by `rgbGen const` over the lightmap. With vertex light, `VertexLightingCollapse` (`tr_shader.c`) collapses each opaque shader to one stage. It keeps the best-ranked image stage (the white image, since the lightmap stage ranks -100) and replaces its rgbGen with the vertex light (`CGEN_EXACT_VERTEX`), so the const tint is dropped: white image times light, grey. That hit the track, sand, seats, paint, canopy, ice, every slide lap floor and line, and every pad.
- **`r_picmip 10` leaves no detail.** Images without `nopicmip` are shrunk by 2^10, to 1 pixel (`tr_image.c`, `>>= r_picmip`). The chevron image became its average, a muddy olive.
- **The flags lost their outline and went dim.** They had `nopicmip`, but the collapse kept only the body stage and lit it like a model (`CGEN_LIGHTING_DIFFUSE`), dropping the stock outline stages: a flat, dark card (the white one grey).

Fix (map assets only; no engine change):
- `venues/textures.py` (new) draws the surfaces' images in pure Python: tileable, fixed seeds, 24-bit TGA, about 1 s for the set. EPDM rubber granules for the track, grain and ripples for the sand, painted metal with brush streaks for the barrier and facade, plastic for the seats, a woven cloth for the canopy and the flag bodies, cloudy scratched ice, a painted charcoal slide floor, worn paint for the lines (track, slide lap) and the chevrons, diamond tread plate for the 7 pads, and a grid of diffuser cells for the tunnel lamps. The track, sand, paint, canopy, ice, slide floor and flags are 256 px; seats, lines, pads, the chevron and the lamp are 128 px (the chevron stays one per 64 units).
- Each image holds the old tint as its average colour. So under the lightmap (opengl1, opengl2, preset-ultra) the surface shows the same colour as before, now with low-contrast detail. Under vertex light the collapse now keeps a coloured image times the light: right colour, right detail.
- `venues/shaders.py`: every lit stadium shader is `lit_shader()`, `$lightmap` then `textures/oly/<image>.tga` (`blendFunc GL_DST_COLOR GL_ZERO`, `rgbGen identity`), with `nopicmip`. The images are few and small, and the markings must read at any picmip, as QL does for important markings. The track's lines move from `common/white` to `oly/line` (painted white, `kit.py` T["line"]). The tunnel lamp is its panel image at `rgbGen identity`. The flags get `novlcollapse`: their stages need no light, so they now draw the same under vertex light, outline included. Only the glass keeps `rgbGen const` (one translucent stage, which the collapse does not touch).
- `gen_stadium.py` writes every image in `IMAGES`. The 8x8 flag bodies (`kit.py write_tga`) and `write_chevron_tga` are gone.
- Guard in check.sh (stadium map step): every textures/oly shader with a `$lightmap` stage has `nopicmip` and no `rgbGen const`, and the flags have `novlcollapse`. Against the old shader file it lists 22 lit shaders and both flags.
- Cost: pk3 3.02 MB → 3.73 MB (+0.7 MB of zipped TGAs). The map compile time does not change (bsp 1 s, light 42 s, bspc 48 s on this Mac); generating the images adds about 1 s. q3map2 runs no bounce light here (`-light -fast`, no `-bounce`), so the coloured images do not change the lightmaps.
- **Proof on Titan** (headless, `com_headless 1`, the nightly engine, 1280x720, scratch homes with the nightly's cfgs; `cvarlist` confirmed opengl1 / `r_picmip 10` / `r_vertexLight 1` for competitive and opengl2 / 0 / 0 for ultra). The before pk3 is the same BSP with the old shaders and images (plus `oly/line` aliased to `common/white`). Shots are in `build/r06-shots/shots/` (not committed): `<spot>-<preset>-<before|after>.jpg` and side by side `cmp-<spot>-<preset>.jpg`, for the hurdles start (a), slide lap start (b), lobby pads (c, c2), long jump (d, d2) and the stands (e270, e90). Competitive before: track, lines, barrier, seats, pads and slide floor all flat grey; the track at spot a measures 120,123,128 with no variation. After: red track with white lines, a blue barrier and seats, coloured pads, a dark slide floor with yellow lines. The track measures 69,18,14, the same red as ultra (69,20,38 before, 68,19,38 after: ultra within 1.5 per channel, no regression). The facade and canopy are white, so they stay grey-white under both.

## R-04 preset-ultra glitches on oly_stadium — done for A–C and the wash, D–F explained (needs eyes on Titan)

The user plays `oly_stadium` with the nightly client (`~/Games/openql-nightly`, PID checked: engine bcf49196 + cgame 5f678b54 of 12-26, home `~/Games/openql-nightly/home`) and its `preset_ultra` (`preset-ultra.cfg`, generated by `home/presets-src/genpresets.py`, not in the repo). That preset also runs `profile-ultra.cfg`: `r_pbr 1`, `r_genNormalMaps 1`, `r_deluxeMapping 1`, `r_ssrF0Scale 2.5`... The Olympics home's `preset-ultra.cfg` has no `profile-ultra.cfg`, so no `r_pbr`. Screenshots at the 100 m hurdles start: A white frost along the foot of the hurdles and the walls, B a white smear on the blue barrier, C fiery hurdle bars, D an orange glow on the track, E whitish ghost bots, F a big see-through flag next to the camera; later a yellow green wash at the circlejump start.

Reproduced headless (`com_headless 1`, scratch homepath with a copy of the nightly home's cfgs, `net_enabled 0`, `devmap oly_stadium race`, `exec j.cfg; exec presets.cfg; exec preset-ultra.cfg; vid_restart`, `setviewpos -1652 -2528 40 0`) with the nightly binary and with fork-build e9e2f08b built from source: A, B and C show in both (fork-build had no fix; its renderer differs from the nightly's only by R-01..R-03). Scripts: `/tmp/r04/{start,send,shot,bisect}.sh` on Titan.

Bisect (one `vid_restart` per variant, everything else preset-ultra): A, B and C need all four of `r_pbr 1`, `r_ssgi 1`, `r_ssr 1` and `r_edgeChip 1`; any one off clears them. `r_cubeMapping`, `r_taa`, `r_specularMapping`, `r_normalMapping`, `r_ssrF0Scale`, `r_ssrCubeReplace`, `r_edgeChipSafety` change nothing; `r_ssgiStrength 0.5` only shrinks it. `r_ssgiDebug 1` shows the indirect light saturated white on the hurdles and the barrier within 2 frames of switching it on, so not a slow feedback: the frame held texels that were not finite.

- **Cause 1 (A, B, C): NaN from lightall under `r_pbr 1`.** The PBR path ends in `sqrt(gl_FragColor.rgb)`; some fragments (the edge chip chamfers, with SSR's material on the hurdles and the barrier) come out a hair below zero, and the root is NaN. Invisible on screen. Proof: the same session with an external `lightall_fp.glsl` (`r_externalGLSL 1`, needs `sv_pure 0`) taking `sqrt(max(x, 0))` is clean; the stock one is not. Fix: `sqrt(max(gl_FragColor.rgb, vec3(0.0)))`.
- **Cause 2 (why a NaN burned the frame): SSGI took it as a light at 32 times white.** `RB_SsgiPost` blitted the raw frame into its low resolution copy, the mips spread each NaN over a patch, and the gather's `min(lit, maxLight)` gives `maxLight` for NaN on NVIDIA. Fix: no blit; `PASS_HOT` draws the copy and gives no light for NaN, Inf or anything below zero (guards against any other shader that makes one).
- **Cause 3 (the white or yellow green wash on the barrier and around the start boxes, still there after 1 and 2): SSGI's near-white emitter rule judged with the bounce in it.** A texel near white on screen sent `NearWhite` = up to 3 times its colour, worked out in the trace from the frame as lit, last frame's bounce included. A wall the bounce lit close to white became a lamp, lit itself and its neighbours whiter, and ran up to the cap. Lava already avoided this (`PASS_HOT` judges it on the colour without last frame's bounce). Fix: `PASS_HOT` works out the near-white extra the same way and stores both extras in alpha, in units of the brightest channel (red for lava, so lava is unchanged); the trace's `Emission` keeps only the dimming of dark texels.
- **D and E: the user's forced enemy skin as an SSGI emitter, not fixed.** The user's `j.cfg` has `cg_forcemodel 1`, `cg_enemyModel tankjr/pm`, `cg_forceEnemySkin bright`, `cg_enemyColor 00FF00`: every bot is a fullbright bright green model, which shows near white on screen (whitish ghosts, E). SSGI rightly sees no bounce in them and takes them for lamps: they light the barrier yellow green and the red track orange around them (D, and part of the circlejump wash when bots stand in the start box). After the fix this is bounded, not a runaway, but it still glows. Options: an emitter mask from the main pass (only shaders that glow, lava, sprites send the extra), or no near-white extra for entities. Workaround: `cg_forceEnemySkin ""` or `r_ssgi 0`.
- **F: the station flag, fixed in fork-build.** The nightly's cgame (12-26) predates O-19 (a6800855, 12-27, opaque white station flags), so it draws the see-through stock flag: the "hologram". fork-build draws `textures/oly/flag_white`, opaque. Left as is: the start flag stands on the start line in the middle of the lane, so from the start box it fills the view (`build/r04-shots/15-...`). Move it to the lane's side if that bothers.
- **Circlejump wash:** causes 3 and D/E. In the captures from the circlejump start (-416 7296 24, and from behind it, `14-...`) the start sits on flat ground and no map geometry touches the camera; the spawns are 64 u apart (-512..-320). "Green sloped geometry" against the camera fits a bright green bot model on the next spawn. Not proven: the capture had no bot right at the camera.
- Nightly vs fork-build: everything above happens in both; the nightly also shows F. Updating the nightly to fork-build + R-04 fixes A–C, the wash and F.
- Guard: `tests/renderer_ssgi_regression.c` (run by check.sh) models the PBR root, NaN through `min` on NVIDIA and a white wall in a corner over 200 frames (old: settles at 5.4 times white; new: 1.04); with `-DR04_OLD_LOGIC` it fails 5 checks. check.sh also greps that lightall takes the root of `max(..., 0)`, that `PASS_HOT` drops non-finite texels and judges near white on `own`, and that the raw blit is gone.
- Cost: one blit less; `PASS_HOT` writes 4 channels instead of 1 at the same resolution. Not timed (no `r_ssgiProfile` run).
- Not done: the presets themselves (in the nightly home, not the repo); with the fixes they need no change.
- **Proof on Titan:** before/after in `~/src/j0n3/openql-r04/build/r04-shots/` (not committed): 01–04 before (nightly, fork-build), 05–06 after, 07–08 the barrier wash before the near-white fix, 09–10 after (10: bright green bots in the start box, D), 11–13 bisect and the SSGI burst. Needs eyes in a live game with bots running.

## R-03 opengl2 girders about 19% darker than opengl1 — done (needs eyes on Titan)

V-12: `base_support/support1shiny` (stock) gives 32,28,25 on gl1 and 26,23,20 on gl2. The lightmap data agrees, and `r_ao` / `r_contactShadows` don't explain it. gl1 with `r_fbo 0` gives 27,23,20, the same as gl2, which points to the destination alpha in its lightmap stage (`GL_DST_COLOR GL_ONE_MINUS_DST_ALPHA`). Likely the render FBO alpha differs: check the gl1 and gl2 FBO formats and alpha writes. Low priority, because this is a stock shader and the difference is small.

Diagnosis. The ticket's pointer (destination alpha in the lightmap stage) is right, but it is opengl1 that is off, not opengl2, and the two FBOs don't differ: both are RGBA with real alpha.
- The shader (pak00.pk3 `scripts/base_support.shader`): stage 1 `tinfx.jpg` env map, opaque (alpha 1); stage 2 `support1shiny.png` (RGBA) `blendfunc blend`, which leaves dst alpha `a² + (1 - a)`, below 1 wherever the texture is partly transparent; stage 3 `$lightmap` with `GL_DST_COLOR GL_ONE_MINUS_DST_ALPHA`, so the pixel is `colour × light + colour × (1 - dst alpha)`.
- Reference: the game window has no alpha channel (`sdl_glimp.c` asks `SDL_GL_ALPHA_SIZE 0`), so dst alpha reads 1 and the stage is a plain `filter` (`colour × light`). That is the darker look, and how Quake III / Quake Live shaders were made to look.
- opengl1 `r_fbo 1`: draws into an `RGBA8`/`RGBA16` render FBO (`tr_arb.c` `FBO_Init`) and parses the blend factors as written, so the stored alpha lets part of the unlit colour through: brighter (32,28,25). With `r_fbo 0` it draws to the window: reference (27,23,20).
- opengl2: its render FBO is `RGBA8`/`RGBA16`/`RGBA16F` too, but `r_ignoreDstAlpha` (from ioquake3, default 1, `tr_init.c`) makes the shader parser turn `GL_DST_ALPHA` into `GL_ONE` and `GL_ONE_MINUS_DST_ALPHA` into `GL_ZERO` (`tr_shader.c` `NameTo*BlendMode`), so it gives the reference with or without its FBO (26,23,20).
- Fix (opengl1, no cvar): `NameToSrcBlendMode` / `NameToDstBlendMode` do the same substitution through a shared pure function, `R_OpaqueTargetBlendName` (`code/renderercommon/tr_dstalpha.h`). On the window it changes nothing (alpha already reads 1); with the FBO it gives the window look. opengl2 keeps its own cvar code.
- Trade-off: every shader with a dst alpha blend factor gets darker on opengl1 with `r_fbo 1` (the default), on every map, back to what `r_fbo 0`, opengl2 and the window give. These are rare in stock content (`support1shiny` and the like); nothing in our code draws with dst alpha through shader text.
- For the stadium this means the roof girders get the darker opengl2 look on opengl1 too (V-09 saw "lit grating on gl1, almost black on gl2"). If they should be brighter, that is a map change (our own girder shader or more light there), not a renderer one.
- Not done: `renderervk` parses the factors as written and draws into an alpha attachment, so it likely has the opengl1 bug. Same one-line fix in its `tr_shader.c` if Titan shows it.
- Guard: `tests/renderer_dstalpha_regression.c` (run by check.sh) models the three stages on each renderer, with and without FBO, against the window, over several texture alphas; with `-DR03_OLD_LOGIC` (opengl1 before the fix) it fails 31 cases. check.sh also greps that opengl1 calls the function and that `r_ignoreDstAlpha` still defaults to 1.
- **Proof on Titan:** a map with `textures/base_support/support1shiny` (the stadium roof girders, the V-12 spot), same position and view, `r_mapOverBrightBits 2`. Screenshot the girder pixel in: opengl1 `r_fbo 1`, opengl1 `r_fbo 0`, opengl2 with post-processing on, opengl2 with `r_enablePostProcess 0`. All four must give about 26,23,20 (before: opengl1 `r_fbo 1` gave 32,28,25). Optionally `renderervk` too, to decide the follow-up above.

## O-19 Small Olympics follow-ups — first two bullets done (a6800855, needs eyes); third backlog

- The station flags (start and line) are still the see-through stock flag, so they look pinkish over the red runway. Use an opaque white flag shader of our own, like `textures/oly/flag_red`.
- The join menu before joining says "Race - Olympics Stadium (prototype)". Say Olympics there too when the server has `oly_enable`.
- The stands under the roof are still dark grey (47,45,43).

What was done (first two bullets):
- The station markers are tagged `OLY_FLAG_WHITE` (a new `generic1` bit, so an O-18 cgame keeps the stock look on them) and the cgame draws them with `textures/oly/flag_white` (`OLY_FLAG_WHITE_SHADER`): a solid white card shipped in the stadium pk3 from gen_stadium.py `SHADERS`. The stock outline is white, so on this card it is drawn dark grey. On maps without the shader the stock flag stays. check.sh checks the pk3 has both flag shaders.
- The join menu line is the `CG_GAME_TYPE_MAP` ownerdraw in `intro.menu`, drawn by the cgame (`CG_DrawGameTypeMap`, cg_newdraw.c): it says "Olympics - <map>" when serverinfo has `oly_enable` (`CG_OlympicsGametypeMap`).

## R-01 opengl2 drops overbright when QL post-processing is off — done (needs eyes on Titan: gl1 vs gl2 with post-processing off)

The agent's correction: with post-processing off, gl2 usually has no render FBO (`FBO_Init`, `tr_fbo.c:229-245`, only makes one for MSAA, HDR, post or scene passes), so a fix gated on `tr.renderFbo` changes nothing. gl1 always has one (`r_fbo 1`). The real fix makes gl2 build the render FBO whenever overbright would otherwise be dropped (post off, `r_overBrightBits > 0`, windowed or software gamma). That costs one full-screen blit per frame and changes how every map looks on gl2 for those users, so it waits for the user. `renderervk` matches gl1, but has the same `MAX(2*r_overBrightBits,1)` nit (`vk.c:5329`).

Found by V-08. In `code/renderergl2/tr_image.c:2700`, `tr.overbrightBits` becomes 0 when `r_colorCorrectActive` is 0 (`r_enablePostProcess 0` or `r_enableColorCorrect 0`). opengl1 keeps it through its FBO path (`renderergl1/tr_arb.c:1861`). So on gl2 every map is capped at light 1.0 with those settings, which competitive configs use.
- Fix: when gl2 has `tr.renderFbo`, keep overbright and apply ×2^bits (and `r_gamma`) in the final blit, as gl1's `FBO_PostProcess` does. Apply the same condition in `FilmDisplayTransform` (`tr_film.c:624`) and `R_CaptureGammaCorrect`.
- Nit, both renderers: the colour-correct scale uses the raw `r_overBrightBits` cvar (`MAX(2*cvar,1)`), not `1 << tr.overbrightBits`.
- Check `renderervk` (`tr_image.c:1890`).
- **Proof:** in each renderer, with post-processing off and then on, on the same map, `gfxinfo` overbright bits and screenshot pixels must match. That needs a window, so it's Titan work.

## O-23 Long jump: hops in the run-up are allowed, only the jump over the line counts — done (needs eyes on Titan)

Asked by the user. Today, with a station, the first time a player leaves the ground in the run-up becomes the measured jump, so strafe hopping to build speed ends as "landed before the line" and the only way to jump is to walk up. The athletics rule is wanted instead:
- The run-up is free: any number of hops and strafe jumps before the line, no foul and no reset when landing before the line.
- The measured jump is the one in the air when the player crosses the take-off line, inside the runway width. Distance from the line to the landing, as now.
- Foul only for touching the ground on or past the line before the jump (stepped on the line), landing outside the pit, landing at another height, a second jump (auto hop) after crossing, or too long in the air.
- Check `padjump` (same code) and the long jump bot pilot (O-22) still work. Without a station (`oly_runUp`) there is no line, so the rule stays as it is unless a clean way shows up.

What was done:
- With a station, `OLY_LongJump` keeps the attempt armed through the whole run-up: hops and landings before the line change nothing. Each frame goes through `OLY_LongJumpRunUp` (g_olympics_marks.h): on the ground on or past the line is "stepped on the line"; going over the line in the air, on the runway (the crossing point within `width`, at any height, because the jump pad throws players far above the line), starts the measured jump, with its take-off at the last ground point and the air time from there. Going over it wide of the runway is a foul. After the line nothing changed: the landing ends it (height, pit and distance checks as before), an auto hop or more than 5 s in the air is a foul.
- The old "left the ground without jumping", "took off past the line" and "take off from the runway" fouls are gone with a station; without one (`oly_runUp`) the rule is unchanged.
- `longjump` and `padjump` go to rule version 2, so their records start again (the no-station long jump too: it shares the version).
- Rules, brief and the ready message say hops are fine and the jump goes over the line.
- Bot pilot: the long jump bot hops down the runway while a hop still lands 6 m (`OLY_BOT_HOP_GAP`) before the line, runs the last stretch on the ground (so the jump is no chain jump) and jumps at the line as before. The jump pad bot does not hop.
- A log line `Olympics: takeoff <event> <phase> <hops> <name>` says how many times the jumper landed in the run-up.
- Proof: the regression models runs frame by frame (`TestRunUpRules`): hops then a jump over the line is a jump, walking on over the line is stepped on it, and the hopping bot always gets its jump with any take-off error. smoke.sh wants a take-off after hops from each bot and no long jump foul from them; the bots made 8 hops on the old 76 m runway and marked 4.9 and 5.1 m; padjump still marks 56 m. Not run red: with the old rule the hopping bot would foul at its first landing ("landed before the line").
- Needs eyes on Titan: strafe hop down the runway and jump over the line; land a hop just before the line (no foul); step on the line (foul); hold jump over the line (auto hop foul); padjump.

## O-24 Barriers: no run-up from behind the start — done (needs eyes on Titan)

Asked by the user. In some events a player can go backwards past the start area to build more speed, which is cheating. Go through every event with a station (long jump, padjump, strafe jump, strafe speed, sprint, time trial, hurdles, rocket high jump) and close the back of each start area or runway: walls or `playerclip` in `gen_stadium.py`, plus a game-side check where a wall is not possible (for example, an attempt only arms or starts from inside the start box). Each event gets a run-up length chosen on purpose, written down here. The user will go through the events one by one by hand afterwards.

Run-up lengths chosen (back wall to the line or gate):

| Event | Run-up | Why |
|---|---|---|
| `longjump` | 40 m (1280 u); was 76 m | the athletics runway minimum; 4 bot hops, a few strafe jumps of speed |
| `padjump` | 20 m (640 u); was 40 m | the pad sets the velocity (trigger_push), the run only has to reach it |
| `strafejump` | 124 m (3968 u) to the gate; was open behind | the event is the speed built over that distance; only the back is closed |
| `timetrial`, `hurdles`, `sprint` | a 3 m (96 u) start box, then 100 m; was a flying start from anywhere | room to stand and step off, none to strafe jump up to speed before the clock |
| `rjhigh`, `strafe` | none (no station, from standing) | a run-up adds no rocket height; strafe speed already starts standing still |

What was done:
- gen_stadium.py: `pen()` closes each run-up: a painted wall (2 m, `oly/paint_blue`) across the back and 1.5 m down each side, with `common/clip` above it up to 8 m. Pens behind the long jump, jump pad and strafe jump runways, and across all 8 lanes 3 m behind the 100 m start. The long jump and jump pad runways now start at their walls (grass behind), and their start flags are 2 m in front of them. The plan shows the pens.
- Stations get `"back"`: how far the start area reaches behind `start` (64 u on the runways, 96 u on the track; stations placed in game get 64). It is saved, and part of the station id when set (older stations keep theirs).
- Game: on the runways (long jump, jump pad, strafe jump) an attempt arms only at the start flag and not behind the start area, and going behind it during the attempt ends it ("back behind the start"). The time trial, the hurdles and the sprint practice arm only standing still inside the start box (behind the start line, within `back` and the width); the clock starts on the way out over the line. Leaving the box backwards or sideways disarms, and coming back behind the start line during a run stops it (crossing the start again no longer restarts the clock). Sprint heats are unchanged (held on the line until GO).
- `strafejump`, `timetrial`, `sprint` and `hurdles` go to rule version 2; rules and briefs say so.
- Bots: the run pilot waits for its run to be armed in the box, then goes. The .aas is rebuilt with the walls.
- Proof: regression (`TestRunUpRules`: behind the start area, the start box from behind or the side never arms; the station's `back` is saved, loaded and changes the id only when set); check.sh checks every station with a run-up has a `back`. Smoke: long jump bots (4 hops each on 40 m), hurdles from the box (9.8 s), sprint, jump pad, all green. A player running from behind a wall is not tested in the smoke (bots cannot be put there).
- Needs eyes on Titan, event by event: the pens look right and are not in the way of the flags; try to go round each wall and run in (the attempt must end, or not arm); hurdles/time trial: stand in the box, go; step out of the box backwards or sideways (it must say "Out of the start box"); the long jump with 40 m of hops still feels right.

## O-25 New events — split into O-28 to O-33 (the user asked for all of them: build them, then test, polish and drop by hand)

The user wants more events; details come later. Ideas so far:
- **Flick rail:** targets that appear, hit them with the railgun as fast as possible.
- **Run and rail:** run a course and hit targets with the railgun on the way.
- **Running only:** a pure running race, no weapons and no strafe tricks (or with them: to decide).
- **Ice track race:** a race on a slippery ice track.
- **Plasma climb, several kinds:** climb walls with the plasma gun (height, time, different wall shapes).
- **Grenade jumps:** jumps that need grenade boosts (distance, height or a course).
- Also from before: the flying target, and moving platforms, icefall and padjump from the basement into the stadium.

## Rules for every new event (O-29 to O-33)

The user's request: every event explains itself, so a player who never saw it knows what to do.
- `.brief`: one line, shown in the HUD line and the intro banner. `.rules`: the full rules, said in chat at the intro and on `oly_rules`. Both say what to do, what counts, and what is a foul, in plain words. Add a `.howto` line if the event needs a technique hint (for example "fire the plasma at the wall under your feet while you jump").
- Each event: its own `.version` (1), unit, higher or lower is better, weapon and ammo, whether self damage and fall damage count, round time, and a start that can't be cheated (O-24: no run-up from behind the start).
- Each event has a venue in the map, with its start flag, signs or floor markings where they help, and spawn points used when its round starts.
- README: one section per event (what, how it is measured, fouls). check.sh guard: every event in the table has a non-empty brief and rules under the chat length limit, and its station exists in the map's station file.
- Bots: a bot pilot only where it is cheap. An event with no pilot must not break a round with bots in it (bots stay at the start or spectate; the round ends on time).
- smoke.sh: each new event gets at least one scripted pass that arms it, scores a mark and fouls it once, where a bot or a scripted client can do it; otherwise the regression test covers the scoring function.

## O-28 Base for the new events: split the code, generic parts, Olympic park — done

Do this before O-29 to O-33, so they can run in parallel without touching the same files.
- **Split the game code.** `g_gametype_olympics.c` is over 3100 lines with every event in it. Move the shared helpers into a header (`g_olympics_local.h` or similar) and each family of events into its own file: `g_oly_ev_jump.c` (long jump, padjump, strafe, strafejump, rjhigh), `g_oly_ev_course.c` (time trial, sprint, hurdles, platforms), `g_oly_ev_arena.c` (icefall). The event table is built from one table per file, so a new event only adds lines to its family's file. Add the empty files for the new families too: `g_oly_ev_weapon.c` (rocket, plasma and grenade events), `g_oly_ev_aim.c` (targets), `g_oly_ev_team.c` (combined and team events). Update the Makefile and misc/msvc/qagame.vcxproj. Behaviour must not change: same smoke, same records.
- **Course gates.** A station can list an ordered set of gates (centre, width, height, facing). A course is start, gates in order, finish. Missing a gate is a foul or adds penalty seconds (per event). Reused by slalom, obstacle course, bunny hop curve, ice races and relays.
- **Targets.** A target entity the game spawns from the station file: a shape and size, a hit test by weapon (hitscan trace for rail, LG and shotgun; splash distance for rockets and grenades), pop-up and hide times, a path to move along, and a launcher (skeet). Callbacks for the event: hit, miss, time out. Shots from other players never count.
- **Measures.** Reuse the height and line distance measures, add penalty seconds to timed scores, and an accuracy percentage.
- **Per-event loadout.** Weapon, ammo (infinite or counted), health and armour, self damage on or off, fall damage on or off, set at the start of each attempt.
- **Ice.** A slick surface in the map (`surfaceparm slick` shader) for the ice events.
- **Olympic park.** The infield is full. Extend the map around the stadium with venues for the new families: a shooting range (aim), a climbing tower and rocket field (weapon events), an ice rink, and a park circuit (courses). Split gen_stadium.py into one module per venue, with plots reserved for each family so O-29 to O-32 each own their module. Paths or teleporters from the lobby to each venue; players spawn at the venue of the event when its round starts.
- **Guards.** The check.sh guard of the rules above (brief, rules, station per event). The records regression covers gates, targets and penalty seconds as pure functions.

### Done: what the event agents (O-29 to O-33) use

**Files.** Each family owns one file; nobody else edits it. Events never touch `g_gametype_olympics.c` (rounds, hooks, commands): if an event needs a hook it does not have, say so in the report instead of adding it there (four agents would collide).

| Family | Code | Map venue (`misc/olympics/stadium/venues/`) | Plot (x0, y0, x1, y1) |
|---|---|---|---|
| course (O-29) | `g_oly_ev_course.c` | `circuit.py`; ice races `rink.py` | (1728, 6400, 4736, 14336); ice (4960, 6400, 7968, 14336) |
| jump (O-30) | `g_oly_ev_jump.c` (its part) | `jumps.py` | (-1504, 6400, 1504, 14336) |
| weapon (O-31) | `g_oly_ev_weapon.c` | `tower.py` | (-4736, 6400, -1728, 14336) |
| aim (O-32) | `g_oly_ev_aim.c` | `range.py` | (-7968, 6400, -4960, 14336) |
| team (O-33) | `g_oly_ev_team.c` | existing venues | — |

Shared, read-only for the event agents: `g_olympics_local.h` (types, state, helpers), `g_oly_generic.c` (loadout, courses, targets, measures), `g_olympics_marks.h` (pure rules: add yours there, with tests in `tests/olympics_records_regression.c`), `venues/kit.py`, `venues/park.py`. The O-29 `run` event (200 m on the track) can use the bowl: its station goes in `circuit.py`'s `build()` return value (any venue may return any station).

**Declaring an event.** One line in the family's table, above `OLY_EVENTS_END`; the tables are joined at init in the order jump, course, arena, weapon, aim, team (`oly_event` lists them in that order). Fields (`olyEvent_t`, `g_olympics_local.h`):
- `.name` (playlist, records, station key), `.category` (rotation), `.title`, `.brief`, `.rules`, `.howto` (optional), `.version = 1`, `.unit`, `.decimals`, `.higherIsBetter`, `.mapScoped = qtrue`.
- `.frame`: called every frame for each playing client in practice and competition, `(ent, oc, onGround, hspeed)`. The attempt is `oc->state` (`ATT_IDLE` → `ATT_ARMED` → `ATT_RUNNING`/`ATT_AIRBORNE`); helpers: `OLY_ReadyToArm` (still at the station's start), `OLY_BehindStart` (O-24), `OLY_LineDist`/`OLY_CrossLine` (lines), `OLY_Foul(ent, oc, reason)`, `OLY_Result(ent, oc, score)`. Scores are thousandths of the unit (`OLY_UnitsToScore(units)` for metres and m/s; times in ms). `oc->counter` and `oc->measure` are free for the event; `OLY_ResetAttempt` clears them.
- `.station`: `OLY_STATION_REQUIRED` for anything with a venue (skipped on maps without its station); `.markName` when the station has a second point (finish, line, gate); `.stationName` to share another event's station.
- `.courseRules = qtrue` if teleports, jump pads, water or pushes are part of it; otherwise any of them fouls the attempt before `.frame` runs. `.pushOk` lets a push through (rjhigh: its own rocket).
- `.format` (`OLY_FMT_FREE`, `OLY_FMT_HEATS` with `.heats`, `.heatTime`, or `OLY_FMT_ELIM`), `.roundTime`, `.spawnBack`, `.noRecords`.
- `.bot`: the bot pilot `(ent, oc, ucmd, &yaw)`, or NULL: bots then stand at the start and the round ends on time.
- `.rulesText` / `.briefText`: text that depends on the round (a cvar, a station); `.fired`: the player fired (any weapon).
- `.loadout = {.weapons, .ammo, .health, .armor, .selfDamage, .fallDamage}`: more weapons than `.weapon` (bit mask `1 << WP_*`), ammo per weapon (0: infinite), health (0: 100), armour, and whether own splash and falls cost health (falls then hurt whatever `g_dmflags` says). Applied at every spawn and kept full between attempts (idle or armed); during an attempt counted ammo is not refilled, and health only when nothing hurts. It is a rule, so it lives in the table (a change bumps `.version`), not in the station file.
- `.gatePenalty`: ms per missed gate (0: a missed gate is a foul).
- `.view` (O-39): `OLY_VIEW_SOLO` for an individual event where everyone starts on the same spot: during its round each player sees only themselves, their shots and their targets (see O-39).
- `.targetHit(ent, oc, target, hit)`, `.targetTimeout(ent, oc, target)`, `.targetMiss(ent, oc, weapon)`: target callbacks; `hit->weapon`, `hit->dist` (hitscan: from the eye; splash: explosion to the target's surface), `hit->point`.

**Texts.** `brief`: "Title: brief" fits one chat line (72 visible characters); `rules`: at most 4 chat lines once wrapped at 72; `howto`: one line. The game checks every event at map start (`OLY_TextProblem`) and prints `olympics: N events checked, B with bad texts, S without a station here`; check.sh wants 0 and 0 on the stadium, and smoke.sh fails on any `bad event` or `has no station on this map` line. The rules show in the intro banner (with `How:` and the howto) and on `oly_rules [event]` (new player command); the intro chat stays at three lines (title and brief, format, PBs).

**Station file (from the venue module's `build()`).** Points are standing positions (`kit.pt(x, y, z, yaw)`: floor + 24), yaw the direction of travel. On top of `start`, `mark`, `width`, `back`, a station may list:
- `"gates": [{"x", "y", "z", "yaw", "width", "height"}]`, in order between start and mark: `width` is half the gate (default 128), `height` how far it reaches above and below its point (default 128). `OLY_CourseFrame(ent, oc)` is the whole timed course as the time trial runs it (armed still in the start box, clock at the start line, gates, finish, `OLY_TimedMark` adds `oc->penalty`); a frame of your own can call `OLY_CourseGates(ent, oc, from, to)` each frame and `OLY_CourseMissedAtFinish` at the finish. Going through a gate's plane beside it (within 4 widths) misses it; passing a later gate first misses the ones skipped.
- `"targets": [{"x", "y", "z", "shape": "sphere"|"box", "size", "delay", "up", "path": [[x, y, z], ...], "speed", "launch": [vx, vy, vz], "model"}]`: size is the radius (or half side) of the hit test; `delay` ms before it pops up, `up` ms before it hides (0: until hit); it loops origin → path → origin at `speed` u/s, or is thrown with `launch` and falls (skeet), or stands. `model` defaults to the mega health sphere (stock QL models cannot be scaled: pick one whose size matches). The event spawns them: `OLY_TargetsSpawnAll(owner, delay)` or `OLY_TargetSpawn(owner, index, delay)`; owner is the client (only they see and can hit it) or -1 (anyone's, the shooter gets the hit). `OLY_TargetHide(target)` when a hit ends it, `OLY_TargetsLeft(owner)`, `OLY_TargetIndex(target)`, `OLY_TargetsClear(owner)`. Targets are cleared at every intro, at GO and at the podium. Hitscan (rail, MG, HMG, LG within 768, shotgun as a target 4.3% of the distance bigger) is tested when the player fires, the nearest target not behind a wall; rockets and grenades count as a shot when fired and hit every target within their splash radius when they explode. `oc->shots` and `oc->hits` count per attempt; accuracy is `OLY_Accuracy(oc->hits, oc->shots)` (thousandths of a percent: unit "%", decimals 1).
- `"spawns": [{"x", "y", "z", "yaw"}]`: where players appear during the event's rounds (client number round the list); without them, the start (spread by `.spawnBack`). Not part of the station id.

Gates and targets are part of the station id (records); stations without them keep their old id.

**Measures.** Height: `OLY_TrackPeak(oc, origin)` (`oc->peak`), as rjhigh. Line distance: `OLY_LineDist(&oly.station.mark, p)`. Penalty: add ms to `oc->penalty`, score with `OLY_TimedMark(oc, msec)`. Accuracy above.

**The park (map).** North of the stadium (the map's sky walls moved out to y 14592). Grass at z -8 (`ZGRASS`); paved floors are 8 proud, top at z 0 (`ZG`), like the infield. Each plot has a white border line, an arrival point at its south end (`park.arrival(family)`: plot centre x, y 6784, facing north) where the lobby's teleporter lands, and a pad back to the lobby 320 east and 128 south of it: keep a 768 x 512 area there clear. The lobby has five coloured pads (x -3776, y -448 aim, -224 weapon, 0 jump, 224 course, 448 ice). A paved walk runs along the plots' south ends (y 6080 to 6336). The rink (`rink.py`, built by O-28): ice `RINK = (5216, 7168, 7712, 14080)`, top z 0, shader `textures/oly/ice` (`surfaceparm slick`), boards 48 high with a 512 gap in the middle of the south side. Outdoors needs no lights: keep the stadium's sun 30, skylight 56 and `_ambient` 24 (tuned for `r_mapOverBrightBits 2`, comments in `venues/shaders.py`). Each venue module has `build(m)` (geometry inside `PLOT`; returns `{event: station}`) and `plan(rect, text)` (the plan SVG). `gen_stadium.py` builds them in order; `venues/kit.py` has the writer (`m.box`, `m.prism`, `m.ramp`, `m.entity`), textures `T` and `pen()` (O-24 start pens).

**Judgement calls.** The loadout is in the code table, not the station file (it is a rule). The rules are not repeated in the intro chat (it keeps its three lines, O-16); they are in the banner and `oly_rules`. Team events (O-33) still need teams designed first. Target timers do not stop during a game pause (attempts are reset then anyway). The generic course, loadout and target code is exercised in the smoke test only through the time trial, hurdles and the stock loadout; gates and targets get their first in-game use with O-29 and O-32 (their pure rules are tested).


## O-29 Course events — done (needs eyes and hands on Titan, below)

The plan:

- **Running only (`run`):** 200 m on the track. Jumping is a foul: no strafe or bunny hop tricks, just ground running. Time counts.
- **Bunny hop curve (`bhopcurve`):** a U-shaped or figure-8 lane with gates on the bends. Any movement technique. Time counts; a missed gate is a foul.
- **Slalom (`slalom`):** poles to pass on alternate sides, gates between them. Time counts; touching a pole or missing a gate adds 2 s.
- **Obstacle course (`obstacles`):** steps, gaps to jump, a narrow beam, a low tunnel to crouch through. Time counts; falling off sends you back to the last checkpoint.
- **Ice race (`iceline`):** 100 m straight on ice. **Ice circuit (`icecircuit`):** a short ice track with bends and gates. Time counts.

### Done

All six are timed courses (`g_oly_ev_course.c`): the generic `OLY_CourseFrame` of O-28 (armed standing still in a 3 m start box, the clock from the start line to the finish line, gates in order), gauntlet only, no damage, `.version` 1, seconds with 3 decimals, lower is better. Players spawn in the start box (`.spawnBack` 48). Venues: `venues/circuit.py` (the park circuit, and the 200 m's box and lines on the stadium track) and `venues/rink.py`. The station file gets 6 more stations (smoke.sh counts them from the pk3).

| Event | Where | Course | Fouls, penalties | Round |
|---|---|---|---|---|
| `run` | stadium track: east bend, north straight, lanes 1-4 | 200 m anticlockwise, measured 10 u (30 cm) out from lane 1's inside edge: 2496 u of bend (start at 20.6 degrees on the east bend) and 3904 u of straight to x -1600 | a jump (in the air going up faster than 50 u/s, `OLY_RunJumped`), in the box too; 6 gates every 12 degrees round the bend across lanes 1-4 (160 either side): leaving the lanes is a missed gate, a foul | `oly_roundTime` |
| `bhopcurve` | park circuit, west | an S of three 12 m lanes (384 u) between two medians 4 m high (128 u, more than CPM's double jump), bends of 472 u outer radius round the medians' ends; 207 m along the lanes' middle | 5 gates on each bend, a missed gate is a foul. Any technique. (A U cannot be a course here: its finish faces back, and the game wants the start behind the finish.) | 180 s |
| `slalom` | park circuit, middle | a 16 m lane (512 u), 140 m; 10 striped poles 6 m high on the lane's middle, 12 m apart (384 u), the first 16 m from the start; each pole's white floor line shows the side to pass (left first, then alternating); its gate is that side, 120 u either side of a point 128 u off the pole | +2 s per pole passed on the wrong side (`.gatePenalty` 2000) and +2 s per touch of a pole (a box 2 u wider than the player, from above step height, touches something solid; counted when the touch begins, `OLY_TouchBegins`). Straight down one side: 5 gates missed, +10 s, slower than weaving | `oly_roundTime` |
| `obstacles` | park circuit, east | 116 m: run-in, 3 steps of 40 u (a jump each: more than a step up, less than a jump), a deck 120 u over a sand pit with gaps of 3, 4 and 5 m (96, 128, 160 u; a run jumps about 216 u), a beam 16 u wide and 24 m long, a tunnel 16 m long and 48 u high inside (standing is 56, crouched 40; playerclip above it), the finish on the deck, a ramp down | a fall (standing 48 u below the last checkpoint, `OLY_FellOff`) puts you back, still, at the last checkpoint passed (4 gates: top of the steps, after the gaps, after the beam, in the tunnel; the tunnel's gate is only 24 u high, so going over the tunnel misses it, a foul); the clock runs on. `.courseRules` (the move back is a teleport) | 180 s |
| `iceline` | rink, west | 100 m straight on ice in a 16 m lane, from a concrete mat (nobody can stand still on ice); 108 m of ice after the finish to slide out on; a board 4 m high keeps the circuit apart | none but the common ones; anything goes (on slick ground acceleration is the air's, so strafing speeds you up) | `oly_roundTime` |
| `icecircuit` | rink, east | three 14 m lanes (448 u) between two islands 7 m wide (224 u, 128 high), two hairpins 14 m deep closed by boards; start mat in lane 1, finish in lane 3; 220 m | 6 gates (each lane's ends and each hairpin's middle), a missed gate is a foul | 180 s |

Finish lines on ice are paint with grip, so they lie 16 u past the finish (a player's box reaches them as the origin crosses the line). The 200 m's start line and finish line are 1 u proud of the stadium track (its floor is the bowl's).

**Rules in `g_olympics_marks.h`** (O-29 block at the end): `OLY_RunJumped`, `OLY_FellOff`, `OLY_LastCheckpoint`, `OLY_TouchBegins`, `OLY_SLALOM_PENALTY`. Regression (`TestCourseEvents`): the jump rule, the slalom's gates with the stadium's numbers (weaving misses none; straight down one side or along the lane's edge misses 5, +10 s), touches, falls, checkpoints, the tunnel's gate.

**Bots.** `OLY_BotCourse`: the time trial's pilot, and on the run it heads for the next gate's centre, then the finish; it never jumps. Used by `run`, `bhopcurve`, `slalom` and `iceline`; `obstacles` and `icecircuit` have no pilot (bots stand at the start; the round ends on time). smoke.sh: the six events step through their intros (the game's text and station check passes), and with bots a round of each piloted event gives a time from each bot within a range a foul or a penalty would leave (run 19-24 s, bhopcurve 19-25 s, slalom 15-19 s, iceline 9-13 s). The fouls and penalties are covered by the regression test, not by the smoke (a bot that fouls on purpose is not cheap). The smoke's engine timeout went from 180 to 420 s (the bot step is longer).

The new events are not in the default `oly_playlist` (O-35 decides that).

**Needs eyes and hands on Titan:**
- The 200 m: the start box on the east bend (pen walls rotated to the bend), the start and finish lines 1 u over the track (no flicker, no stumble); a run hugging lane 1 is 20 s at 320 u/s.
- The bunny hop curve: is a 12 m lane and a 472 u bend fun at bunny hop speed? The medians at 4 m: high enough to stop jumping over with CPM?
- The slalom: does the pole touch fire only on real touches (it would also fire on anything solid beside the lane: there is nothing); can the poles and their white lines be read from the start?
- The obstacle course: can every gap be jumped in VQ3 from a run on the deck; does the tunnel force a crouch and is it readable; does a fall put you back cleanly (no hitch, facing the course)?
- The ice races: how they feel (VQ3 and CPM); whether the finish strip's grip is noticed; whether the hairpins are too hard on ice (boards to bounce off); the ice's look.

## O-30 Movement jump events — done (needs eyes and hands on Titan, below)

- **Circle jump (`circlejump`):** from standing at the line, one circle jump: no run-up, a single jump. Distance counts.
- **Ramp jump (`rampjump`):** run up to a ramp, jump off its top edge. Distance from the edge to the landing counts (a height version can come later). Best with CPM physics, but works with both.
- **Trampolines (`trampoline`):** a row of jump pads; go from pad to pad and land on the target at the end. Score: points by how close to the target's centre.
- **Controlled fall (`drop`):** fall from a high platform onto a small platform below, landing without losing health (fall damage on). Score: the smallest platform reached, in levels.

What was done. Code in `g_oly_ev_jump.c` (after the old events: `MJ_*`, the table's last four lines), venue in `venues/jumps.py` (the park's middle plot), pure rules at the end of `g_olympics_marks.h` (`OLY_CircleJumpStep`, `OLY_RampStep`, `OLY_OnSquare`, `OLY_PadUnder`, `OLY_PadStep`, `OLY_TrampolinePoints`, `OLY_DropLanding`, `OLY_LandingPoint`; tests in `TestMoveJumpRules`), README section "Saltos de movimiento (O-30)". All four with gauntlet only, version 1, a start flag and four spawns. Three lanes run north from the walk, each with an O-24 pen 2 m behind its start flag; the drop tower stands north of the circle jump. After a try, a player standing still 2 s far from the start (8 m away, or 1 m below it: in a pit, at the foot of the tower) is put back at the start (`MJ_BackToStart`), because the pits and the tower's foot are a long walk back.

| Event | Rules | Numbers (why) | Mark | Bot |
|---|---|---|---|---|
| `circlejump` | stand still at the flag, then one jump: the first time you leave the ground, with a jump, behind the line; distance from the line to the landing in the pit at take-off height | start 2 m behind the line, wall 2 m behind the start: no straight run-up. At most 8 m (256 u) of movement from arming to the take-off, counting every unit (a circle jump from standing uses 3-5 m; circling for ground speed doesn't fit). Pit 20 m, a line every metre | m, 2 decimals | yes: a plain run of 2 m and a jump at the line (5.8-6.3 m) |
| `rampjump` | run-up free (hops fine, O-23 style), up the ramp, off its top edge; the flight that goes past the edge must start on the ramp (16 u above the runway or more); distance from the edge to the landing in the pit (at the runway's height) | 24 m runway (a few hops of speed, not a strafe-jump record), ramp 16 m long and 6 m high (20.6°, walkable: normal z 0.94). In CPM the ramp's upward speed adds to the jump (`pmove_RampJump`); in VQ3 the jump is 270 flat, so marks are far apart and records are kept apart anyway (O-26). Pit 60 m (a CPM ramp jump at 600 u/s lands about 29 m out), a line every metre, a wider one every 5 m | m, 2 decimals | yes: runs, jumps near the edge (VQ3 9.5-10.7 m, CPM 10.8-12.7 m) |
| `trampoline` | from the flag onto the first pad; each pad must be touched in order; touching the ground before the target, or skipping a pad, is a foul; landing on the target scores by the distance to its centre | 5 pads 20 m apart (640 u), 4 m square, each throwing 8 m high (`trigger_push` at a `target_position` 256 above the pad, halfway to where the throw comes down: 1.6 s in the air). With no steering each throw comes down off the next pad: 7 m long (the first: runners touch it at its near edge), 5 m to the side, 5.5 m long, 5 m to the other side, then 6 m long and 3 m to the side of the target's centre. Never short: steering in the air can brake and drift sideways in VQ3 (air accel 1: about 400 u over a throw), but not speed a throw up. Target 20 m after the last pad: 10 rings of 1 m painted on a 24 m square | points: 10 in the middle ring, one less each ring out, 0 (a foul) past 10 m | yes: steers each throw by its landing point (10 points every try) |
| `drop` | from the flag on top of the tower, step down onto the next platform, and on; a landing anywhere else (the ground, a platform skipped) ends the try, and so does a fall that costs health; standing still 5 s on a platform ends it too; mark: the lowest platform reached (none: foul) | 8 levels 7 m (224 u) apart. Walking off 7 m is under the fall damage threshold (`PM_CrashLand` delta 35.8 of 42); jumping off adds 45 u and lands at 43.1: 5 damage. Missing one falls 14 m or more: delta 72, 10 damage. Platforms 10, 8, 7, 6, 5, 4, 3 and 2 m square, gaps 2, 2.5, 3, 3.5, 4, 4.5, 5 and 5.5 m between them, shifted 3 to 4.5 m sideways in turn: walking speed (320 u/s for the 0.75 s of a 7 m fall, 7.5 m) reaches every one, so it is precision, not speed. The top is 70 m up (12 m square, the spawns), the bottom platform 14 m above the ground. Fall damage is on for this event only (loadout `.fallDamage`); a fall is noticed by its damage (`lasthurt_mod` `MOD_FALLING`), not by health going down, which a handicap does on its own | levels | yes: walks toward the next platform, steers down onto it (8 levels every try) |

The trampoline pads and the drop's platforms are the station's `gates` (a point on top at standing height; `width`: half the side): the game reads where they are from the station file, and moving one starts new records.

**smoke.sh:** the four intros; with bots, a round of each where a bot makes a mark in range (log line `Olympics: mark <event> active <score> <bot>`). The fouls have no scripted client; their rules are covered by `TestMoveJumpRules` (stepping on the line, too much movement, leaving the ground without a jump, a take-off from the runway, going round or beside the ramp, pads skipped or out of order, the rings, platforms missed or skipped, and the fall damage numbers above).

**Shared code, not changed (for whoever owns it):**
- A bot with a low skill has a handicap (skill 1: 50 max health), but `OLY_ApplyLoadout` gives it 100, which then ticks down a point a second. Harmless in the other events; the drop works round it (above). `OLY_FillHealth` could cap at `STAT_MAX_HEALTH`.
- The bot pilots are perfect at steering (10 points and 8 levels every try): fine for the smoke, but they don't vary like the long jump's take-off error does. Not worth more code now.

**Needs eyes and hands on Titan** (yellow pad in the lobby, or `oly_event <name>`), in both physics:
- Circle jump: is 8 m of movement enough for a good circle jump; does the 2 m box behind the line feel right; marks around 8-9 m in CPM?
- Ramp jump: CPM ramp jumps off the 20.6° ramp; does VQ3 still feel worth playing; is 24 m of runway right?
- Trampolines: can a VQ3 player correct the 5 m offsets in the air (it is designed to need about half of what air control gives); is the target readable from the last pad; how often do good players score 10 (ties)?
- Drop: are the last platforms (3 and 2 m) hard but fair, do players understand "don't jump" from the howto; the tower's look (white columns, yellow tops) and its shadow; the 2 s auto return.

## O-31 Weapon movement events — done (needs hands on Titan, below)

Self damage on; health refilled at each attempt.
- **Rocket long jump (`rjlong`):** one rocket, from standing at the line; distance to the landing at the same height counts.
- **Double rocket high jump (`rjdouble`):** two rockets, the second fired in the air; the highest point counts.
- **Plasma climb, height (`pcheight`):** climb a flat wall with the plasma gun; the highest point counts.
- **Plasma climb, time (`pctime`):** climb to the top ledge of a tall wall; time counts.
- **Plasma climb, ledges (`pcledges`):** a wall with ledges and overhangs; reach the top; time counts.
- **Grenade jump, distance (`gjlong`):** grenades only; distance counts.
- **Grenade jump, high platform (`gjplatform`):** reach a high platform using grenades; time counts.
- **Rocket and plasma circuit (`rpcombo`):** a short circuit that needs a rocket jump and a plasma climb; time counts.
- **Rocket speed tunnel (`rjtunnel`):** a long tunnel; keep speed up with rockets; the average speed through it counts.

### Done

Code in `g_oly_ev_weapon.c` (nine events, category `rocket`, `plasma` or `grenade`), pure rules at the end of `g_olympics_marks.h` (`OLY_WpnStandingFire`, `OLY_DoubleRocketFire`, `OLY_ClimbCheck`, `OLY_BoostedJump`, `OLY_InStrip`, `OLY_AverageSpeedScore`, tested in `TestWeaponEvents`), venue in `venues/tower.py`. Not in `oly_playlist` yet: the user drops them in after trying them (`oly_event rjlong`...).

| Event | Start (can't be cheated) | Mark | Fouls | Loadout | Round |
|---|---|---|---|---|---|
| `rjlong` | still at the flag; the rocket from the ground or 400 ms after a jump, in the 64 u start circle, behind the line (3 m ahead), under 5 m/s (160 u/s: a standing jump with air strafe stays under it, a run does not) | line to landing, m | 2nd rocket, fired away/past the line/moving, walked over the line before take-off, landed outside the 16 m field, before the line or at another height, rocket did not push, 8 s in the air | RL, health 100 | 120 s |
| `rjdouble` | still at the flag, 3 m from a 48 m wall with a 2 m scale; 1st rocket as rjhigh | peak above take-off, m | 2nd rocket from the ground, a 3rd, landing without the 2nd | RL, health 100, armour 100 (two point-blank VQ3 rockets are 100 damage) | 120 s |
| `pcheight` | still at the flag, 3 m from a 64 m wall; 5 s from the first shot or jump | peak above the floor in the 5 s, m | did not climb (the climb ends on touching ground) | PG, health 100, armour 200 | 150 s |
| `pctime` | still at the flag; the clock starts on the first move (16 u), jump or shot | time to stand on top of a 24 m wall | back on the floor after getting 2 m off it, 2 min | PG, health 100, armour 200 (about 40 point-blank bolts) | 180 s |
| `pcledges` | as pctime | time to the top of a 32 m wall: full ledge at 8 m, 4 m overhangs at 16 m (gap east) and 24 m (gap west), 5 m gaps; playerclip round the sides and back (O-43 replaced it: six floors with holes, 30 m) | as pctime | as pctime | 240 s |
| `gjlong` | the long jump's runway: 20 m from a pen, hops fine (O-23 rules) | line to landing, m | the jump over the line had no grenade push (at take-off or in the air), stepped on the line, landed outside/elsewhere | GL infinite, health 100, armour 100 | 150 s |
| `gjplatform` | as pctime | time to stand on a 16 m platform behind an 8 m one (one grenade jump tops out near 13 m) | as pctime | GL, health 100, armour 150 | 180 s |
| `rpcombo` | 3 m start box, clock at the line | time to the finish line 2 m onto a 20 m wall; 23 m of run-up, then a 16 m striped strip | touching the strip, back behind the start, 1 min | RL + PG infinite, health 100, armour 200 | 240 s |
| `rjtunnel` | 3 m start box, clock at the line | 128 m over the time, m/s | back behind the start, 1 min | RL 5 rockets, health 100, armour 150 | 180 s |

- **Physics:** the rocket follows `oly_physics` (VQ3 splash 100, knockback 1, cap 200; CPM 84, 1.1, cap 160). The plasma and grenade cvars are not in the presets nor in the record hash (shared files, not touched): they are the factory's on both. If an admin changes them, marks mix. Proposed for the owner of `g_olympics_physics.[ch]`: add `g_knockback_pg`, `g_knockback_pg_self`, `g_splashdamage_pg`, `g_splashradius_pg`, `g_velocity_pg`, `weapon_reload_pg`, `g_knockback_gl`, `g_splashdamage_gl`, `g_splashradius_gl`, `g_velocity_gl`, `weapon_reload_gl` to the rule cvars (and, if wanted, VQ3 values to its preset: plasma knockback 1).
- **Bots:** none has a pilot (O-36 added `rjlong` and `rjtunnel`). `OLY_BotCommand` levels the bot's pitch after the pilot runs, and every event here aims down. A hook that lets a pilot set the pitch would make `rjlong` and `rjtunnel` pilots cheap. smoke.sh checks a round of `rjlong`, `pctime` and `rjtunnel` with two bots in it goes on with no mark, foul or error.
- **smoke.sh:** steps through the nine intros, runs a whole `rjlong` round, and the bot step above. The station count now comes from the pk3's station file (other venues add stations too). No scripted mark: no client can aim down in the smoke test, so the scoring is in the regression.

### Needs hands and eyes on Titan

- Play each event under `cpm` and `vq3`: are the numbers right? `rjlong` with a 5 m/s cap at the shot; `rjdouble` reaching the 48 m wall top is impossible; `pcheight` in 5 s; can `pctime`/`pcledges` be climbed with armour 200 (self damage on)? Is the plasma climb possible at all with the factory's plasma knockback? `gjplatform`'s 8 m first step with one grenade; `rpcombo`'s 16 m strip only with a rocket; `rjtunnel` with 5 rockets.
- The venue: the walls' 2 m bands, the field lines, the clip round `pcledges` (try to climb its sides and back: you should not), the tunnel's clip lid, the light in the tunnel and between the walls.
- The texts: brief, rules and howto in the banner and `oly_rules` for each.

## O-32 Aim events — done (needs eyes and hands on Titan, below)

Weapons with infinite ammo unless said; only your own shots count. Code in `g_oly_ev_aim.c`, venue in `venues/range.py` (the shooting range, west plot), pure rules at the end of `g_olympics_marks.h` (tests at the end of `tests/olympics_records_regression.c`), README section "Pruebas de puntería (O-32)".

**Common to the events shot from a spot** (all but runrail): the station's start is a white square on a paved pad, with the start flag. Stand still on it (500 ms, `OLY_ReadyToArm`) and the try starts; the first target shows 1 s later (2 s in skeet) and the clock or the count starts with it, so waiting gains nothing. Leaving the spot (more than 64 u, `OLY_AtStart`) is a foul; a try over 90 s is called off. Targets: the mega health sphere (radius about 12), hit size 14. Each station's `mark` is the far end of its field with `width` its half width, only so the core plants flags there (it plants none without a `markName`). The bot pilots (flickrail, raildist, lgtrack, runrail) walk onto the spot, turn to the target up and fire once aimed; they never look up or down (`OLY_BotCommand` keeps pitch 0), so they only shoot targets level with their eye.

| Event | What | Mark | Numbers (why) | Bot |
|---|---|---|---|---|
| `flickrail` | 10 targets one by one, drawn from 16 places on a 150° arc, 16 m away (512 u), half at eye height, the rest 26 to 190 high | s from the first target to the last, lower better, 2 decimals | up 3 s each (rail reload 1.5 s plus a flick); next one 0.3 s after a hit and at least 40° from the last; missed shot +0.5 s, target let go +1 s (on top of the 3 s it cost) | yes: hits the eye-level ones, lets the rest go |
| `runrail` | start box (3 m, pen behind, `OLY_CourseFrame`), 64 m red lane with low walls, 8 targets over it (2 past the finish) | s start to finish + 3 s per target still up at the finish | 64 m is ~7 s of running; 8 shots at 1.5 s reload do not fit in that, and 3 s per target left is more than a reload: stopping to shoot pays | runs, no shots (24 s of penalties) |
| `skeet` | 20 discs, one every 2.5 s, left and right house in turn, each thrown a bit differently (vx 380-460, vy 120-360, vz 520-640 u/s), 1.5 s in the air | hits of 20 | rail or shotgun (loadout), player's pick: the shotgun's hit size grows 4.3% of the distance, the rail reaches. 2.5 s gives one rail shot per disc; round 180 s (a try is 52 s) | no (needs pitch) |
| `lgtrack` | one target on a 6-point loop 14 m ahead, 300 u/s (a strafing player), z 40 to 130 | % of 10 s on target: hitting cells / (10 s / LG refire 50 ms), so not firing counts as off; 1 decimal | 10 s, LG range 768 > the farthest point (604) | yes: tracks with a one-frame lead |
| `rocketmove` | a ball rolling on a paved field 32 m away, 256 u/s on a 4-point loop; 10 rockets (counted ammo) | points: each rocket up to 10 by how close to the ball's surface it goes off (10 on it, linear to 0 at 120 u, the rocket's splash) | rockets pass through targets and go off only on the world, so the ball rolls on the floor: shoot the floor where it will be. The try ends when the 10 have gone off, or 4 s after the 10th is fired | no |
| `raildist` | 12 targets one at a time, 24 m to 200 m, 16 m apart (768 u + 512 u each), offset sideways up to 6 m, 4 s each; a white line on the lane at each | m of the farthest hit, down the range (not sideways) | one shot each: a miss or a target let go ends the try; missing the first is a foul (no mark) | yes, with a yaw error of up to 0.5° at skill 1 (`OLY_BotErr`): hits out to about 60-120 m |
| `flyingtarget` | one target on a 5-point loop 12-24 m ahead and 10-20 m up, 420 u/s, for 30 s | rail hits in 30 s (at most 20, the reload) | railgun only (see below) | no |

**smoke.sh:** all seven intros (station loaded, texts checked); with bots, a round each of flickrail, raildist, lgtrack and runrail where a bot arms and makes a mark in a sane range (log line `Olympics: mark <event> active <score> <bot>`). The station count is now read from the pk3's station file (it was fixed at 7, and every event agent adds stations). skeet, rocketmove and flyingtarget have no scripted shooter: their scoring rules are in the regression test (`OLY_AimRocketPoints`, `OLY_AimTrackShare`, `OLY_AimFlickPenalty`, `OLY_AimRunRailPenalty`, `OLY_AimRangeDist`, `OLY_AimFlickNext`).

**Where the targets fall short** (O-28 asked: the shared code was not changed; these need a hook or a change in `g_oly_generic.c`, `g_missile.c` or `g_gametype_olympics.c`; all done by O-34, see there):
- Rockets and grenades go through targets (contents 0) and only go off on the world, so nothing explodes in the air: the flying target is rail only (the backlog said rail or rockets) and the moving target rolls on the floor. A proximity fuse (a missile goes off when it passes within a target's size) would allow both.
- The hit sphere is centred on the entity origin, but the mega health sphere is drawn about 5 u higher (its model's bounds are z -7 to 17). The hit size is 14 to cover most of it; the hit test should use the model's centre.
- Targets are `SVF_SINGLECLIENT`: a spectator following a player does not see that player's targets.
- No hit feedback but our centre prints: a sound (or a small explosion) on a hit would help a lot, especially in lgtrack.
- A bot pilot cannot set its pitch, so bots skip any target above or below their eye.
- A station without `markName` gets no flag at all, so every aim event has a `mark` (the field's end) only for the flags.
- Stock models cannot be scaled: every target is a 12 u sphere; a disc for skeet and a bigger ball for rocketmove would read better.

**Needs eyes and hands on Titan:** walk the range (teleporter red pad in the lobby, or `oly_event <name>`): are the targets easy to see against the grass, the white walls and the sky; is the 5 u offset of the sphere noticeable; play each event once: flick up time 3 s, skeet disc speed and 2.5 s rhythm (rail and shotgun), lgtrack speed, the rolling ball's speed and the 4 s end wait, raildist at 150-200 m (is the target visible at all?), flyingtarget's height and speed; the runrail targets past the finish; and the numbers above, which were chosen on paper.

## O-33 Combined and team events — done (needs several people on Titan, below)

- **Pentathlon (`pentathlon`):** five events in a row (chosen from the others); each mark gives points from a table; the sum counts.
- **Relay (`relay`):** teams of two to four; each runs a leg and hands over by touching a zone. Team time counts.
- **Team time trial (`teamtrial`):** the team runs the course; the time of the last one in counts.
- Needs teams in the Olympics mode (it is race, free for all): design that first and write it down here.

### Design

**Teams (relay and team trial).** The mode stays race, free for all. The engine's red and blue teams are not used: they change the gametype's scoreboard, spawns, chat and score rules, and two colours do not fit 3 to 8 teams. Teams are the game's own, a number per player (`olyClients[i].team`), formed by the game.
- **When.** At the start of the round's intro, from who plays then, and again at GO only if someone joined or left meanwhile (practice is played in the intro's teams). During the competition they are fixed.
- **How many, how big.** n players: under 2, no teams (below); 2 or 3, one team, against the clock; 4 or more, k = ceil(n/4) teams but at least 2, sizes differing by at most one, so every team has 2 to 4 (4: 2+2, 5: 3+2, 7: 4+3, 9: 3+3+3, 13: 4+3+3+3). Pure function `OLY_TeamCount`/`OLY_FormTeams`.
- **Balance.** By each player's personal best in the event's course (relay: the time trial's 100 m; team trial: the bunny hop curve): known PBs best first, then the players with none (and bots) in random order, dealt in snake order (1, 2, ..., k, k, ..., 1, 1, ...) into teams with room. Eight players with PBs 1 to 8 end 1+4+5+8 against 2+3+6+7.
- **Odd sizes.** Relay: as many legs as the biggest team has members; in a smaller team the first runners run again (a team of 3 against teams of 4: its first runner also runs leg 4, sent back to the start box when his first leg ends). Team trial: a team's time is its m-th member in, m the smallest team's size, so a bigger team may lose its slowest; one team alone needs everyone in.
- **Solo and very small servers.** A team event needs 2 players (`.minPlayers`): with fewer it is skipped in the rotation. `oly_event relay` still starts it; nobody has a team then and the round ends on time. 2 or 3 players make one team that plays against the clock (no medals: they need two teams).
- **Late joiners.** In the intro or practice: in a team from GO (teams formed again). During the competition: they wait for the next round (told so, standing at the start).
- **Leaving.** Relay: the legs go round the teammates still there; the runner of the leg under way leaving voids that try. Team trial: a team with fewer members left than m counts its last one in.
- **Bots** are players like anyone (no PB: dealt at random). They run legs and team trials with a course pilot (the course events' one, written again in the team file): stand still in the box, go when it is their turn, head for the next gate, then the finish. A team of bots only takes no medal.
- **Shown.** A chat line with the teams when they are formed (`Teams: 1 Ann, Bob | 2 Cid, Dan`), a log line `Olympics: team <event> <n> <names>`, a centre print to each player with their team, and a second small line on the HUD under the event line (`Team 2: Cid, Dan`), sent by the server command `olyteam` (cleared at the next intro).
- **Format and marks.** Free format: a team makes as many tries as fit in the round; its best counts. Each member gets the team's mark as their round entry (results list them with `team N`).
- **Records: none** (`noRecords`) for relay and team trial. The teams are drawn again every round, so the same named team seldom meets twice: its record would stand forever, and a personal best would mostly say who you were drawn with. Round results and medals only. **Medals per team:** each person in the 1st, 2nd and 3rd team gets that medal; it takes at least two teams with a person in them, and `oly_minMedalPlayers` people (pure function `OLY_AssignTeamMedals`).

**Relay (`relay`).** On the time trial's 100 m (`timetrial` station: 3 m start box, 8 lanes). Everyone waits in the start box. A try: the leg 1 runner stands still in the box and goes; the clock starts at the start line. Each leg is start line to finish line. The handover is the finish: when a runner crosses it, the next runner (standing in the box) is released, gets `GO!` and goes. Crossing the start line before your release is a false start, and so is any teammate with a leg still to run crossing it out of turn: the try is void. Going back behind the start or a time over 3 min void it too. Team time: from leg 1's start to the last leg's finish (reaction at each handover included), on the server's clock (each crossing placed within the frame from the command clock). After a try (mark or foul) the team goes back to the box.

**Team time trial (`teamtrial`).** On the bunny hop curve (`bhopcurve` station: 207 m S, 10 gates). The team stands in the start box; the team's clock starts when the first one crosses the start line, and the others must cross it within 10 s (later is out of the try). Each runs the course through its gates (a missed gate puts that runner out of the try). The team's time is when its m-th member crosses the finish. The try ends at that finish (a mark) or when too few can still finish (no mark), or at 3 min; then the team goes back to the box.

**Pentathlon (`pentathlon`).** Five events in a row, each an ordinary round of its own: `longjump`, `hurdles`, `circlejump`, `flickrail`, `rjlong` (a jump, a run, a movement trick, aim and a rocket; all with a station on `oly_stadium` and an attempt of a few seconds; four have a bot pilot). Each leg keeps its intro, practice, competition and podium, and its marks, personal bests, records and medals count for that event as always; the banner, chat and HUD title say `Pentathlon 2/5: 100 m hurdles`. After each leg, each player's round best gives points from the table below (no mark: 0) and the chat shows the standings. After the fifth leg's podium comes the pentathlon's podium: the **mark is the total points**, ranked, with medals, saved as a personal best and record like any individual mark (key `pentathlon@<map>#r1-<physics>`; a new table is a new `.version`). Who joins late scores 0 in the legs missed. `oly_event` or a map change mid-way drops it (no pentathlon mark). In the playlist it is one entry (category `combined`); a solo player plays it against his PB.

Points, decathlon style: P = floor(1000 x (d / |R - B|)^C), d how much better than B the mark is (0 or worse: 0 points), so B gives 0 points and R gives 1000 (better than R gives more). C in quarters (x^(q/4) by square roots: no `pow` in the game module).

| Leg | Unit | B (0 points) | R (1000 points) | C | A bot's mark (smoke) |
|---|---|---|---|---|---|
| `longjump` | m | 2.00 | 8.00 | 1.5 | 5.0 m: 353 |
| `hurdles` | s | 16.000 | 8.000 | 1.75 | 10.0 s: 604 |
| `circlejump` | m | 3.00 | 9.00 | 1.5 | 6.0 m: 353 |
| `flickrail` | s | 40.00 | 10.00 | 1.25 | 30 s: 253 |
| `rjlong` | m | 2.00 | 14.00 | 1.25 | no pilot: 0 |

Why these: B is a mark anyone gets by trying (a standing jump, a jog with a stumble, 10 flick targets all let go), R a very good one as far as we know (the long jump's 40 m runway, the hurdles' 100 m at strafe speed, the circle jump's 8-9 m in CPM, a flick a second). The exponents follow the decathlon's (runs about 1.8, jumps 1.4, throws 1.05), so time saved is worth more near the top. All of R needs tuning on Titan with real players.

**Shared code (small, contained hooks).** In `g_olympics_local.h`: `olyEvent_t` gets `.legs` (the combined event's legs), `.minPlayers` and `.phaseStart` (called at the start of the intro, the practice and the competition); `olyClient_t` and `olyEntry_t` get `team`; `olyState_t` gets the pentathlon in progress (`combo`, `comboLeg`). In `g_gametype_olympics.c`: the rotation skips events over `.minPlayers`; a combined event is available when its legs are; the intro of a combined event starts its first leg, and a leg's podium goes on to the next leg or to the final podium; the title says the leg; a leg's results give points; entries keep the team, results show it, and team rounds give medals per team; `OLY_EventPB` gives a player's PB in another event (team balance). The cgame gets the `olyteam` command and the HUD's second line. Nothing in `g_oly_generic.c`, the target code or `g_olympics_physics.c`.

### Done

Code in `g_oly_ev_team.c` (the three events, the teams, the team course frame and its bot pilot, the pentathlon's points), pure rules at the end of `g_olympics_marks.h` (`OLY_TeamCount`, `OLY_TeamSize`, `OLY_FormTeams`, `OLY_AssignTeamMedals`, `olyPentathlonTable`, `OLY_Points`, `OLY_RelayRunner`, `OLY_TeamTrialAlive`), the hooks above in the core, the `olyteam` command and HUD line in the cgame (`cgs.olympicsTeam`), README section "Pruebas combinadas y por equipos (O-33)". As designed, with these details:
- The team course frame is `OLY_CourseFrame`'s (box, start line, gates, finish) with the crossings going to the team instead of a mark; each crossing gets a server time (`level.time` less the part of the frame after the crossing, from the command clock), so teammates' times are on one clock.
- A relay runner with another leg later in the try is sent back to the box when the leg ends; others who are done may wander (crossing the start then is no foul). A false start is a crossing by the released runner's teammates who still have a leg to run.
- The core logs `Olympics: intro pentathlon (leg 1 of 5, longjump)`, then each leg as a normal round (`oly_status` says `event hurdles (pentathlon 2/5)`), `Olympics: points pentathlon <leg> <points> <total> <name>` after each leg, and the final as `active`, `results` and `podium` of `pentathlon`.
- No new stations: the relay is on `timetrial`'s, the team trial on `bhopcurve`'s (`.stationName`). Not in the default `oly_playlist` (with O-35's playlist decision).

**Proof.** Regression `TestTeamEvents`: team counts and sizes for 2 to 64 players (2 to 4 each, one apart), the snake draft (PBs 1-8 make 18 against 18; higher is better; players with no PB after the rest in draw order), team medals (teammates share, bots none, a team of bots no place, one team or a short round none, a fourth team none), the table (each leg's B is 0 and R 1000, worse or no mark 0, better than R more, the bots' marks above, the exponent's top-end weight), relay legs and the team trial's alive rule. Shown red once each: dealing round robin instead of snake ("snake: 2nd and 3rd in team 2"), the exponent a quarter short ("longjump 5 m"), medals per entry ("teammates share the medal"). smoke.sh: the three intros (texts and stations checked by the game); with the two bots, one team of two in `relay` (20.2 s: two 100 m legs, the handover at once) and `teamtrial` (20.6 s), the same mark for both and each in range (18-26 s, 19-27 s); the whole pentathlon, leg by leg, with each bot's mark the sum of its points (before merging O-34: Sarge 1874, Grunt 1553: long jump 493-595, hurdles 604, circle jump 354-400, flick rail 377, rocket long jump 0; after it, with O-34's flick rail, 2065-2440 in CPM and 2074-2249 in VQ3).

**Needs several people on Titan** (team events need humans; bots only make one team of two in the smoke):
- With 4 and with 5 players: the teams in the chat, the centre print and the HUD's second line; whether the balance by PBs feels fair; someone joining during the intro (new teams at GO) and during the competition (waits).
- Relay: the handover (does `GO!` come in time to react; standing in the box ready), a false start, a team of 3 against a team of 4 (its first runner sent back for leg 4), a runner leaving mid-leg.
- Team trial: starting together, the 10 s window, a missed gate putting one out, the time at the last one in (and at the m-th with teams of different sizes).
- Medals per team on the podium and in `oly_pb` afterwards; no records or PBs for these two.
- Pentathlon: the five legs in a row (about 15 minutes with the default times: maybe shorter practice for legs 2-5?), the standings after each leg, the final podium and record (`oly_top pentathlon`). The points table's R values were chosen on paper (8 m long jump, 8 s hurdles, 9 m circle jump, 10 s flick rail, 14 m rocket long jump): tune with real marks, then bump `.version`.

## O-34 Targets: what O-32 found missing — done (needs eyes and hands on Titan, below)

Found by O-32, the first real user of the targets (O-28). Each one needed shared code, so O-32 left them:
- **Rockets and grenades pass through targets** and only explode on the world. Add a proximity fuse (or make targets solid to the owner's missiles) so a rocket explodes on a target. Then `flyingtarget` can allow rockets (the backlog asked for rail or rockets) and `rocketmove`'s ball need not roll on the ground.
- **Hit feedback:** no sound or effect on a hit, only centre prints. Add a hit sound and a small burst on the target, for the shooter.
- **Spectators can't see targets** (only their owner does), so following a player shows him shooting at nothing. Show a client's targets to whoever follows him.
- **Visual offset:** the mega health sphere draws about 5 u above the hit centre (O-32 used hit radius 14 to compensate). Draw targets centred on their hit test, or use a model that is.
- **Fixed size:** stock QL models can't be scaled, so every target is a sphere of about 12 u. A scalable target (a shader on a sprite or a generated model in the stadium pk3) would let far targets (raildist at 150-200 m) be bigger and skeet discs look like discs.
- **Bot pilot can't pitch:** bots only shoot targets at eye height. Let the pilot aim in pitch too.
- **Start flags need a mark:** with no `markName` the core places no start flag, so O-32's stations carry a dummy `mark`. Let a station have a start flag on its own.

### Done

- **Proximity fuse** (`OLY_MissileFuse`, g_oly_generic.c, called from `G_RunMissile` in g_missile.c before the world impact): a player's rocket or grenade that passes within a target's size of it (the target's own motion in the frame included: `OLY_FuseHit`, pure, in g_olympics_marks.h) goes off there, on the target's surface, so the splash test that follows gives distance 0. Only the owner's targets (or anyone's, owner -1), only while an event with targets is live. Plasma is left out.
- **Spectators:** targets (and the hit burst) go to the owner and to every spectator following the owner (`SVF_CLIENTMASK`, `OLY_TargetVis`/`OLY_TargetSeenBy`, pure). The server stops with an error on a client mask when a viewer's client number is 32 or more, so on servers with more than 32 slots the old rule stays: the owner alone.
- **Hit feedback:** every target hit bumps the shooter's `PERS_HITS`, so the cgame plays its hit beep (and a follower hears it: the playerState is the followed one's). It sounds with `cg_hitBeep` 1 to 3 and 10; modes 4 to 9 play from the damage plum, which a target hit has not. A hitscan hit also shows a small plasma burst on the target (a temp entity with the target's visibility; at most one per 250 ms, for the lightning gun); a rocket's own blast is its burst.
- **Centred and scalable:** a target without a `model` is tagged `OLY_FLAG_TARGET` (generic1) with its hit size in `angles2[0]`; the cgame draws it as a sprite of that radius (a sphere's outline: centred on the hit test, any size) with `textures/oly/target` (red and white rings with a dark rim, alpha tested, fullbright), shipped in the stadium pk3 (`venues/shaders.py`, `write_target_tga`). A map without the shader (`trap_R_RegisterShader` 0) or an older cgame draws the mega health sphere as before. A `model` in the station file still draws that model. A separate clay look for skeet was left out: the disc reads as a disc already.
- **Bot pitch:** `oc->botPitch` (degrees, down positive) is zeroed before the pilot runs and sent after it (`OLY_BotCommand`); pilots that do not set it look level as before. The aim pilots look at their target (`vectoangles`); a still target is shot once yaw and pitch have settled, a moving one once seen for 350 ms. For O-35: the `rjlong` and `rjtunnel` pilots can now look down.
- **Start flag on its own:** `.startFlag = qtrue` in the event table plants the start flag on a station with no second point. Six aim events use it and dropped their dummy `markName`/`mark`/`width` (their station ids change; `runrail` keeps its finish). icefall (no second point either) is unchanged.
- **The aim events use them:** `flyingtarget` v2: railgun and rocket launcher (infinite), radius 20; a rocket counts when it goes off on the target (fuse: distance under 2), a splash near it does not; its bot shoots rockets led by their flight time, so the smoke test runs the fuse in the game. `rocketmove` v2: the ball is radius 24 and a rocket that reaches it goes off on it; it still rolls on the ground (the floor next to it keeps scoring: in the air, a miss gives nothing and the event turns into flyingtarget). `raildist` v2: targets grow with distance, radius 14 at 24 m and 2 more each (36 at 200 m). `skeet` gets the rail bot. flickrail, lgtrack and skeet scoring did not change (no version bump), only their station ids.
- **Tests:** `OLY_FuseHit` (near and wide passes, short of it and past it, a moving target crossed, a box, a missile inside) and the visibility rule (owner, follower, free spectator, other player, over 32 slots) in `tests/olympics_records_regression.c`; each guard shown red once by a mutation (target motion ignored; owner alone; a mask on any server size). smoke.sh: the bot loop adds `flyingtarget` (rockets, 0 to 40 hits) and flickrail's lower bound is now 13.5 s (bots that pitch hit all ten: nine 1.5 s reloads).

### Needs eyes and hands on Titan

- The disc: does it read against the grass, the white walls and the sky; at 200 m (radius 36); is the alpha edge clean in both renderers and with `r_mapOverBrightBits` 2; skeet discs and the flying target.
- Fire rockets at `flyingtarget` and `rocketmove`: does the rocket go off on the target where it looks like it touched? Grenades at any target.
- Follow a player with `follow` in an aim event: you see their targets, hear their hit beep and see the bursts. A free-flying spectator sees none.
- The hit beep with your `cg_hitBeep`, and the plasma burst: too much in `lgtrack`?
- The start flag on each aim spot.
- The bots looking up and down (flickrail high targets, skeet, flyingtarget with rockets).

## O-35 Physics presets cover plasma and grenade; new events in the playlist — done (playlist by O-38)

Found by O-31.
- **Done (below):** the `oly_physics` presets (O-26) and the record rules hash set the rocket's knockback but not the plasma gun's or the grenade's: those come from the factory, so an admin changing them mixes marks. Add `g_knockback_pg(_self)`, `g_splashdamage_pg`, `g_splashradius_pg`, `g_velocity_pg`, `weapon_reload_pg` and the `_gl` ones to both presets (VQ3 and CPM values) and to the hash. Records of the O-31 events are new, so no migration.
- The new events (O-29 to O-32) are not in `oly_playlist` yet: they are played with `oly_event`. Once tried by hand, add them, maybe one playlist per family. Decide with the user.
- Bot pilots can't set pitch (`OLY_BotCommand` resets it after the pilot): see O-34. With pitch, `rjlong` and `rjtunnel` pilots are cheap. Done in O-36.
- **Done (below):** found by O-30: `OLY_ApplyLoadout`/`OLY_FillHealth` give 100 health even to handicapped bots (max health 50), whose health then ticks down. Cap the fill at `STAT_MAX_HEALTH`. `drop` detects falls by `MOD_FALLING` meanwhile.

### Done: plasma and grenade in the presets

Both presets set 50 cvars now (11 new), and the rules hash covers 58 (the same 11 added at the end). VQ3 takes Quake 3's values (`fire_plasma`/`fire_grenade`: splash 15 within 20, grenade at 700; Quake 3's knockback is the damage, so every scale is 1). CPM takes Quake Live's `race` factory (`scripts/factories.txt` in pak00) as its rocket already did: CPMA's own weapon changes are not modelled, and the CPM marks saved so far (Titan and smoke run `race`) were made with exactly these values.

| cvar | engine default | QL `race` | VQ3 | CPM |
|---|---|---|---|---|
| `g_knockback_pg` (others) | 1.10 | 1.25 | 1 | 1.25 |
| `g_knockback_pg_self` | 1.30 | 1.30 | 1 | 1.30 |
| `g_splashdamage_pg` | 15 | 15 | 15 | 15 |
| `g_splashradius_pg` | 20 | 32 | 20 | 32 |
| `g_velocity_pg` | 2000 | 2000 | 2000 | 2000 |
| `weapon_reload_pg` | 100 | 100 | 100 | 100 |
| `g_knockback_gl` (also yourself: there is no `_gl_self`) | 1.10 | 1.10 | 1 | 1.10 |
| `g_splashdamage_gl` | 100 | 100 | 100 | 100 |
| `g_splashradius_gl` | 150 | 150 | 150 | 150 |
| `g_velocity_gl` | 700 | 800 | 700 | 800 |
| `weapon_reload_gl` | 800 | 800 | 800 | 800 |

Left to the factory: `g_damage_pg/gl` (direct hits; no event hits itself directly), `g_accelFactor_pg`, `weapon_gravity_pg` (no factory sets them).

- **Code:** the rule list moved to `g_olympics_physics.h` (`olyRuleCvars`, `OLY_RULES_LEGACY` 46, `OLY_RULES_O26` 47, `OLY_WeaponRule`), so the test sees it. The map start log says `olympics: physics cpm, N cvars set, record keys cpm-<hash>`, then `olympics: marks from before O-35 (rules cpm-<O-26 hash>) are filed under cpm-<hash>`.
- **Migration, decided:** the hash changes for every event, and the marks saved so far were set today on test servers, but the O-26 machinery made it cheap, so they move. At map start the game also hashes the O-26 list (the first 47 cvars: the preset's movement and rocket, the same values as now) and `OLYR_AddMigration` files keys ending in `#r<N>-<physics>-<that hash>` under the new rules (merged as in O-26, `.bak` first; log `olympics: N marks from before O-35 in M ... player files now keyed ...`). The marks of the plasma and grenade events (`pcheight`, `pctime`, `pcledges`, `gjlong`, `gjplatform`, `rpcombo`, by the event's weapon and loadout) only move when the factory's plasma and grenade cvars were the preset's: true for CPM on `race`, false for VQ3, whose plasma and grenade marks keep their old keys (other rules, never ranked against the new ones). `OLYR_SetMigration` now clears a list of up to two migrations; a pre-O-26 mark goes straight to the new rules.
- **The O-31 events under both presets** (estimates with `G_Damage`'s numbers, not played): CPM is the factory O-31 was designed on, so nothing changes. VQ3:
  - plasma climbs: a point-blank bolt by your feet pushes 15 × 1 × 5 × 0.95 ≈ 72 u/s up, 10 a second: 716 u/s² against gravity 800 (CPM: 19 × 5 × 0.95 ≈ 91, 906 u/s², it climbs). So a VQ3 plasma climb only slows the fall: from a jump (270 u/s) a perfect climb tops out near 270²/(2 × 84) ≈ 430 u, 13.5 m, after 3 s. `pcheight` still scores (much lower than CPM: kept apart anyway). `pctime` (24 m wall, no rest) is impossible in VQ3. `pcledges` (ledge at 8 m, overhangs at 16 and 24 m to stand on) and `rpcombo` (20 m wall, rockets for the climb's start) look possible.
  - grenades: a grenade at your feet with a jump gives 270 + 500 = 770 u/s, about 11.6 m (CPM 820 u/s, 13 m): `gjplatform`'s 8 m and 8 m more are in reach, `gjlong` throws at 700.
  - Not changed: one venue serves both physics, and a lower `pctime` wall would make it trivial in CPM. Options for the user after trying it on Titan: leave `pctime` out of VQ3 playlists, or a VQ3 station with a lower top. Also seen: armour over max health (200, 150) ticks down 1 a second during an attempt (`ClientTimerActions`), so a 2-minute climb loses up to 120 of it; not changed.

### Done: health cap

`OLY_LoadoutHealth` (g_olympics_marks.h): the loadout's health (100 when the event sets none), never over `STAT_MAX_HEALTH` (a handicap of 50 gives 50). `OLY_ApplyLoadout` and `OLY_FillHealth` use it, so a handicapped bot's health no longer ticks down from 100 between attempts.

### Tests

- **`tests/olympics_records_regression.c`:** every cvar a preset sets is in the rules (but `g_knockback_rl` and `g_knockback_z`, pushes on others), the 11 new rules are in both presets, the list positions of the O-26 and legacy hashes, the VQ3 and CPM values above, `OLY_MigrateKey` on `<physics>-<hash>` keys; a planted O-26-era file: a VQ3 migration with a skip moves the long jump and leaves the plasma mark and the other physics' keys; a CPM one with both migrations moves a pre-O-26 mark straight to the new rules; a third migration is not kept, the same rules or none move nothing. `OLY_LoadoutHealth` with and without a handicap. Red once: without the 11 rules (`preset vq3 sets g_knockback_pg, which is not in the record rules`), without CPM's plasma and grenade (`same cvar count`), with no health cap (`handicap caps the loadout health`).
- **smoke.sh:** plants O-26-era long jump and `pctime` marks under the logged O-26 rules: after `map_restart` both are filed under the new rules on CPM (race factory), only the long jump on VQ3.

## O-36 Bot pilots for the weapon events; smoke margins — done

- O-34 gave bot pilots pitch. Pilots for the O-31 weapon events where cheap: `rjlong` and `rjtunnel` first (O-31 said they become cheap), then plasma climbs and grenade jumps if a simple pilot scores; others stay `.bot = NULL`. Each pilot gets a smoke step that wants a mark in a range, with CPM and VQ3.
- The smoke's flick rail lower bound (13.5 s) is 0.4 s under what the bots score now (13.875 s): too tight, a fast run fails the check. Make the bounds of every bot mark in smoke.sh come from one table with sane margins.

### Done

- **The rocket of the attempt was never taken (a bug since rjhigh).** `rjhigh`, `rjlong` and `rjdouble` tell the attempt's own rocket by its fire time, `s.pos.trTime`; but an exploding missile goes through `G_SetOrigin` (g_missile.c) before its splash, which sets `trTime` to 0, so every rocket that hit something fouled the attempt ("pushed by something else"; `OLY_Foul` logs nothing, so the smoke never saw it). Now `G_InitGentity` (g_utils.c) stamps `spawnTime` (a free gentity field) and the three checks use it (`OLY_WpnAttemptRocket` in g_oly_ev_weapon.c, `OLY_RocketHighPush` in g_oly_ev_jump.c). The rules did not change.
- **Pilots** (g_oly_ev_weapon.c, after the events): a rocket jump is one command that turns the bot's back to the way it goes, looks down (`oc->botPitch`), jumps and fires; the next command faces the way again. Nothing is timed: the bots fire when the launcher is ready and they stand still (rjlong) or land (rjtunnel), so other rocket numbers change the marks, not whether there is one. `rjlong`: to the flag, still, a rocket at 60° down, then forward in the air toward the field's middle: 11.08 m VQ3, 12.08 m CPM. `rjtunnel`: armed in the box, over the line running, a rocket at 50° down (back turned, still running) at every landing while the 5 rockets last: 18.25 m/s VQ3, 26.13 m/s CPM. Both bots score the same (no aim error), no fouls. They depend on the rocket's preset values only (O-26), not on the plasma or the grenade.
- **No plasma or grenade pilot.** A plasma climb pilot (walk to the wall, jump, hold forward, fire at the wall under the feet, stop firing over the top) was tried before O-35 landed, with the factory's plasma (the race factory: CPM's preset values now) under both movements. CPM climbs at any angle from 60° to 72° down: `pcheight` 72 to 74 m in 5 s, `pctime` 3.3 s. VQ3 movement (no air control) climbed only at exactly 72°: 71° and 73° never reached the 24 m top. With O-35's VQ3 plasma (weaker: see O-37) a VQ3 climb tops out lower still. Too fragile for the smoke, so no pilot. Grenade jumps need fuse timing and steering onto platforms or over a line: not cheap. They keep `.bot = NULL`.
- **Found:** `pcheight`'s 64 m wall is meant to be out of reach in the 5 s, but a CPM bot climbing at 70° peaks at about 73 m (over the top, then onto it). CPM's plasma did not change in O-35, so this stands: a number for the user to look at with O-37.
- **smoke.sh:** one table, `bot_bounds`, has every bot mark's range (name, low, high in the log's units, what the bots score); `in_bounds name value...` checks them and `bounds name` prints a range for the failure. Rule limits (10 points, 8 levels, 24 to 200 m) stay; the others have about 15 % or more round what the bots score under both physics. Changes: flickrail 12-60 s (was 13.5), sprint and hurdles 8.5-12 s, padjump 45-68 m, run and bhopcurve 17.5-24 s, slalom 14-19.5 s, iceline 8.3-12 s, runrail 26-40 s, circlejump 4-8 m, rampjump 7-16 m, long jump 3.5-7.5 m (4-8 m with no station); rjlong 9-14.5 m, rjtunnel 15-31 m/s. The weapon step (`bot_weapon`, the events with a pilot) runs a round of each and wants each bot's best mark from the results in range; `pctime` still checks bots without a pilot stand and the round goes on.

## O-37 Follow-ups from O-35: plasma climb under VQ3, armour decay — done (pctime CPM-only in the rotation by O-38)

- **`pctime` can't be done under VQ3** (O-35's sums: each VQ3 plasma ball pushes about 72 u/s up, ten a second, less than gravity; a perfect climb levels off near 13.5 m, the wall is 24 m), and `pcheight` gives far lower marks. One venue serves both physics. Options: leave `pctime` out of VQ3 playlists, or a lower wall for VQ3. **Needs the user** after trying it on Titan.
- **Armour above max health ticks down** one point a second during an attempt (loadouts give 200 or 150), so a 2 minute climb loses up to 120. Keep the loadout armour from decaying during an Olympics attempt (or give it as health-independent protection), so the start of an attempt and its end are under the same rules. Autonomous. **Done:** `OLY_ArmorDecays` (g_olympics_marks.h, tested) says no while an attempt runs (state past armed) and the armour is at most the loadout's; `ClientTimerActions` asks `OLY_ArmorTicksDown` before the tick. Only damage takes it now; between attempts the loadout refills it as before; outside Olympics nothing changes. No event's numbers relied on the decay: no mark reads armour, it only made long self-damage attempts (rocket and plasma climbs, 150 to 200 armour) a little less forgiving towards their end.

## O-26 Server physics: VQ3 (vanilla) or CPM — done (needs hands on Titan, below)

Asked by the user: a server runs the Olympics with one physics or the other, chosen by the server admin, so every event is played with VQ3 or CPM movement. Records and personal bests are kept apart per physics, the marks saved so far are filed under the physics they were made with, and the HUD, the intro and the join menu say which physics the server runs.

### Research

- **What this pmove can do (`bg_pmove.c`).** Each player moves with one of two hard-coded rule sets: PQL when `PMF_PROMODE` is set, VQL otherwise. `ClientSpawn` sets the flag when `pmove_AirControl` is not 0. `PM_SetMovementConfig` runs on every move and sets these from the flag, so their cvars do nothing:
  - PQL: air control 150, air accel 1.1, air stop accel 2.5, strafe accel 70, strafe wish speed 35, walk accel 15, circle-strafe friction 5.5, chain jump mode 3.
  - VQL: no air control, air accel 1, walk accel 10, wish speed 400, chain jump mode 1.

  So `pmove_AirAccel`, `pmove_AirStopAccel`, `pmove_StrafeAccel`, `pmove_WishSpeed`, `pmove_WalkAccel`, `pmove_CircleStrafeFriction` and `pmove_ChainJump` do nothing, and `pmove_AirControl` is only an on/off switch. Everything else does come from cvars: `JumpVelocity`; the chain jump's window and bonuses (`ChainJumpVelocity`, `StepJumpVelocity`, `JumpVelocityScaleAdd`, `JumpVelocityTimeThreshold(Offset)`); `RampJump(Scale)`, `JumpVelocityMax`, `StepJump`, `CrouchStepJump`; `AirSteps` (0 is Quake 3's step check); `StepHeight`, `AutoHop`; `BunnyHop` (QL's forward over-acceleration); `JumpTimeDeltaMin`, `WalkFriction`, the water scales, `DoubleJump` and `CrouchSlide`. The rocket's push comes from `g_knockback`, `g_knockback_rl(_self)`, `g_knockback_z(_self)` (the splash's push up, Quake 3's `dir[2] += 24`), `g_max_knockback`, `g_splashdamage_rl` (the splash damage is the push), `g_splashradius_rl` and `g_velocity_rl`.
- **Factories (`sv_factories.c`).** They load from `scripts/factories.txt` (QL's pak00) and `*.factories`. `SV_ApplyFactory` sets a factory's cvars and puts the previous factory's back on a switch. QL's `race` factory is PQL: `pmove_AirControl 1`, `pmove_RampJump 1`, `pmove_JumpTimeDeltaMin 50`, `pmove_WeaponRaiseTime/DropTime 10`, `pmove_noPlayerClip 1`, `g_knockback_rl 1.10`, `g_knockback_pg 1.25`, `g_knockback_z 40`, `g_max_knockback 160`. `vca` has the same; `duel` only tweaks VQL. No factory sets the accel cvars, since they would do nothing.
- **Prediction.** `G_SendPmoveInfo` puts 32 `pmove_*` cvars in `CS_PMOVEINFO` on the frame after one changes, and `CG_ParsePmoveParams` sets the same `PM_Set*` values on the client. `pmove_AirControl`, `pmove_DoubleJump` and `pmove_CrouchSlide` are not in that configstring. They only act through `pm_flags` (`PMF_PROMODE`, `PMF_DOUBLE_JUMPED`, `PMF_CROUCH_SLIDE`), which comes with the player state (24 bits on the wire). So the client predicts PQL or VQL from the flag and everything else from the configstring. The rocket cvars are server only (no prediction). Nothing new had to be sent. `oly_physics` goes in the serverinfo for the HUD and menus only.
- **Records.** Keys were `<event>@<scope>#r<version>-<hash>`, where the hash is FNV-1a over 46 rule cvars, every `pmove_*` among them. So marks made with different physics already never met, but nothing said which physics a key was. On Titan and in smoke.sh the server runs `map oly_stadium race`, so every mark saved so far is PQL, the CPM-like physics. With the stock race factory their rules hash is `4e138a76`; the pre-O-26 game module prints exactly that.
- **Found on the way:** the game's `trap_FS_GetFileList` was a stub that returned no files (the game API had no import for it). So the server boards were never rebuilt from the player files at map start: a restart forgot every record until someone set a new mark. Personal bests worked, because they open the player's file by name. Fixed below (game API 12).

### Presets (`code/game/g_olympics_physics.h`)

Both presets set the same 39 cvars, so neither leaves anything of the other behind. `oly_physics` is latched, archived and in the serverinfo; the default is `cpm`, because the records saved so far are PQL. At map start `OLYP_Apply` sets the preset's cvars and logs `olympics: physics cpm, 11 cvars set, record keys cpm-4fc250ed`. At map end `OLYP_Restore` puts back what it changed, so the next map, Olympics or not, starts from the factory's values. An unknown value falls back to `cpm` with a log line.

- **VQ3:** VQL (no `PMF_PROMODE`) with QL's additions off:
  - jumps: 270 flat, with no chain bonus (`JumpVelocityScaleAdd 0`, since mode 1 is forced), no ramp jump, no step or crouch-step jump, no minimum time between jumps
  - steps: no air steps, step height 18
  - no hold-to-hop (`AutoHop 0`) and no QL forward bunny hop
  - water 0.5/0.7
  - rocket: 900 u/s, splash 100 within 120, knockback 1 (on yourself too), push cap 200, 24 up.

  **What differs from real VQ3:** only what cvars reach was audited. Hard-coded differences between QL's pmove and Q3's (stop speed, overclip, landing, knockback time) were not. Physics frames follow the client's command rate (there is no `pmove_fixed` here), so 125 fps jump heights depend on the player's `com_maxfps`, as in Quake 3. Weapon switch times stay the factory's (10 ms; Quake 3 is 200/250). `AutoHop 0` is vanilla, but players used to holding jump will notice.
- **CPM:** PQL, which gives CPM's air control 150, air stop accel 2.5 and strafe accel 70. On top of that:
  - CPM's double jump: +100 up when jumping within 400 ms of the last jump, also on stairs. That is chain mode 3 with a 400 ms window and an offset of 1, so the tapering branch never runs, with `ChainJumpVelocity` and `StepJumpVelocity` 100.
  - additive ramp jumps, air steps, step jumps
  - step height 18, jump 270, hold-to-hop on, no QL bunny hop, no crouch-step jump
  - water 0.5/0.7.

  **What differs from real CPM:** air accel 1.1 instead of 1 and strafe wish speed 35 instead of 30. Walk accel 15 and circle-strafe friction 5.5 are PQL's; CPMA's ground values were not checked against its source. All of these are hard-coded in `PM_SetMovementConfig`, and changing them would change PQL for every QL factory and break prediction for older clients. The rocket stays as QL's race factory (PQL: 1000 u/s, splash 84, knockback 1.1, cap 160, 40 up on others, 24 on yourself). CPM's rocket and its other weapon, armour and item changes are out of scope.
- **The stadium under both:** jumpsim takes a physics now (`jumpsim <run-up> <cap> <jumps> <last cap> vq3|cpm`). With the existing `platform_levels.json` and `design_levels.py`'s slack, every platform level is still reachable. Tightest margins: QL defaults 55 u, VQ3 46 u, CPM 78 u. Perfect hops are about 1.5% shorter in VQ3 (jump 270) and about 9% longer in CPM.

### Records kept apart

- The rules part of every key is now `<physics>-<hash>`, as in `longjump@*#r3-cpm-1a2b3c4d`. The hash also covers `g_splashdamage_rl` now. `oly.rulesHash` holds it, so the check for "physics changed during the round" covers the physics too. The rule list and the hash moved from `g_gametype_olympics.c` to `g_olympics_physics.c`.
- **Migration:** before setting the preset, the game hashes the old 46-cvar list as the cvars are then, which is the factory's values, since the preset puts its own back at map end. The factory's `pmove_AirControl` says which physics those marks are (1 → cpm, 0 → vq3). When the server runs that physics, `OLYR_Init` rewrites every player file's keys that end in `#r<N>-<that hash>` to `#r<N>-cpm-<new hash>`. The `.bak` is written first, and a key the file already has is merged: the better mark keeps its date and the attempts add up. It logs `olympics: N marks from before O-26 in M verified player files now keyed cpm-...`. A VQ3 server leaves them alone (`... were made with cpm, not vq3: left as they are`), and they move the first time the server runs CPM. The old PQL marks then count as CPM marks, although they were made with jump 275, QL's bunny hop and splash 84: so their flights were about 2% longer (4% higher) than under the CPM preset. An admin who wants a clean CPM board deletes them.
- **Game API 12:** `trap_FS_GetFileList` is a new import at the end of `gameImport_t`. Engines before 12 still get the old no-files behaviour. Side effect: the game now also reads QL's `scripts/extras.arena` and `holiday.arena`, as the engine already did (167 arenas parsed instead of 148).

### Shown to players

- The HUD line is `Long jump - practice (CPM)`, and the intro banner title is `Long jump (CPM physics)`.
- The join menu shows `Olympics CPM - Olympics Stadium`. Older servers that say nothing show the line as before.
- The cgame reads `oly_physics` from the serverinfo (`CG_OlympicsPhysicsFromServerinfo`).

### Tests

- **`tests/olympics_records_regression.c`:**
  - `TestPhysics`: both presets set the same cvars; the key values of each preset; legacy physics from AirControl; `OLY_MigrateKey` on any-map, station and race-course keys, on keys already migrated, other hashes, malformed keys and a small buffer.
  - A planted pre-O-26 file is left alone with no migration, then filed under cpm: merged with an existing cpm mark (the better score and its date kept, attempts summed), the station key filed, other rules untouched, no vq3 key, the `.bak` written, nothing moved on a second start, and a CPM mark must beat the old one while VQ3 marks start apart.
- **`tests/olympics_hud_regression.c`:** the serverinfo parse, the HUD line and the join menu line with and without a physics.
- **smoke.sh (`SMOKE_PHYSICS`):** checks the physics log line. It plants a pre-O-26 mark under the logged rules hash and runs `map_restart 0`, then checks the physics line is the same and that the mark was filed under cpm on a cpm server and left alone on a vq3 one. It also checks every round's results key has the physics in it. check.sh runs the main smoke with the default (cpm) and adds a VQ3 smoke with bots and stations.
- **Result:** `misc/olympics/check.sh` ends with `OLYMPICS CHECK OK`. In the VQ3 run the bots still clear every hurdle (10.0 s, the same as CPM); the sprint takes 10.198 s instead of 10.174 s (walk accel 10 instead of 15); the long jumps without a station are 6.75 m.

### Needs hands and eyes on Titan

- **How each physics feels:** `+set oly_physics vq3` or `cpm` (latched: it applies at the next map). Try strafe jumping, CPM air control and double jumps on stairs and ramps, and how high a VQ3 rocket jump goes in `rjhigh` (splash 100, cap 200) compared with CPM.
- **Prediction:** `cg_showmiss 1` while strafe jumping, double jumping, ramp jumping and rocket jumping in both. There should be no prediction misses beyond the usual ones on rocket pushes. Also switch the server from one physics to the other without restarting the client.
- **What players see:** the HUD line `(CPM)`, the banner `(CPM physics)` and the join menu `Olympics CPM - ...`.
- **Records:** the first CPM start on Titan should log the migration line, and `olympics/players/*.json` should have `-cpm-` keys afterwards. Boards now survive a restart (`oly_top`).
- **`olympics-server.sh`** (on Titan, not in this repo) needs a way to pick the physics, for example `+set oly_physics ${OLY_PHYSICS:-cpm}`.
- **Bots:** the hurdles pilot still times its jumps with `OLY_BOT_JUMP_VEL` 275, not the preset's 270. It is left alone because O-23/O-24 change that file, and smoke shows the bots still clear the hurdles under VQ3.

## O-27 Dedicated server hangs on SIGTERM — done

Found on Titan (Linux, fork-build 957965b0) while setting up the multiplayer server: a dedicated server (`+set dedicated 1`) stopped with SIGTERM prints `DOUBLE SIGNAL FAULT: Received signal 11` and hangs; it needs `kill -9`. Ctrl+C in the foreground probably does the same. The server script works around it by sending `quit` through `com_pipefile`. Expected: SIGTERM and SIGINT shut the server down cleanly (same as `quit`), with no segfault. Find why the shutdown path segfaults in dedicated mode with no client (the O-15/dedicated change skips CL_Init, so a client shutdown call on an uninitialised client is a likely suspect) and fix it. Verdict: a test or smoke step that starts a dedicated server, sends SIGTERM and checks it exits within a few seconds with no "SIGNAL FAULT" in the log.

**Done:** not reproduced on macOS arm64 (with or without the Steam game server and sockets): there the signal path exited 1 with no fault, but it still skipped what `quit` does (Com_Shutdown with Steam_Shutdown and the pipefile, FS_Shutdown). The cause was the handler itself, not CL_Shutdown (with no client it only runs the demo window, streamer and replay teardowns, which have nothing to free, and returns): `Sys_SigHandler` ran the whole client and server shutdown (Com_Printf, malloc, VM and game teardown, `exit()`) inside the signal handler, which on Linux can run on any thread (Steam's) while the main loop keeps going. A crash there re-entered the handler ("DOUBLE SIGNAL FAULT: Received signal 11") and called `exit()` again, which can deadlock. Now SIGTERM and SIGINT only set a flag, and the main loop runs `quit "Received signal N"` at the next frame (exit 0); a second one while that is pending `_exit`s at once. Other signals keep the old path. Guard: `misc/olympics/sigterm.sh` (run by check.sh) starts a dedicated server on bloodrun with a `com_pipefile`, sends SIGTERM and then SIGINT, and checks it exits 0 within 5s, shut the server down, removed the pipefile and printed no "SIGNAL FAULT". Red before the fix (pipefile left, exit 1).

## Need eyes (checked with screenshots on Titan, not by agents)

- **V-01:** the track red is too dark, almost maroon. Use a brighter tinted shader of our own.
- **V-02:** the stands are in shadow under the roof and look dark.
- **V-03:** the grass ends abruptly at the sky walls, seen from outside the stadium.
- **V-04:** the rocket jump scale looks like orange brick.
- **V-06:** on a real client (Titan, Steam closed), check that `qkey` appears in the home path, that `cl_guid` shows in the userinfo, and that PBs are saved under `olympics/unverified/guid/`.
- **V-07:** on the opengl1 renderer the long jump sand renders pure white, so the white pit lines are invisible. `ctf/painted_concrete_red` turns white at grazing angles in the sun (its specular and env stages). Use our own matte red track shader and a darker sand tint.
- **V-08:** after V-07 (matte track, halved tints), seen on Titan: the track no longer turns white. Every surface is about twice as bright on opengl1 as on opengl2. On gl1 the sand is still pale cream (254,255,184) and the metre lines fade out. On gl2 the sand is right (tan, sharp lines) but the track is almost black (31,4,3). The upper stands are dark on both. Before tuning more, find why gl1 is 2x gl2: the user's `j.cfg` (overbright cvars?) or a renderer difference in how lightmaps get overbright. Then pick tints that work on both, or fix the renderer mismatch.
- **V-09 (checked):** gl1 and gl2 now match: mean RGB within 0.3, sand 95,84,56, track 72,19,15, seats 29,64,122. The only difference is the roof girders: lit grating on gl1, almost black on gl2. **But the whole map is now dark** (grey concrete, dark seats and grass), far from the "sunny, high brightness" the user asked for. Retune it as V-10 once R-01 lands, because R-01 changes gl2 brightness with post-processing off.
- **V-12 (checked on Titan, 798b3a20, `r_mapOverBrightBits 2`):** R-02 passes (stadium sky matches; bloodrun within about 2 units over 10 frames). Brightness at the default passes: track 145,38,30, sand 192,166,115, seats 60,121,229; it looks sunny, and only the white paint goes over 250. The join menu says Olympics. The white station flags are opaque but have no outline (O-20). The girders are still darker on gl2 (R-03). The stands under the roof are still dark grey (46,44,43, O-19).
- **V-11 (checked on Titan, 3550f9ba):**
  - R-01 passes: opengl2 keeps 1 overbright bit in every setup, both renderers give the same pixels in setups a, b and c, windowed and fullscreen, and the screenshot matches the live window.
  - O-18 passes: the loading screen says "Olympics", the HUD line is fine, the station flags face the runway and stay still, and the landing flag is opaque red.
  - V-10 depends on `r_mapOverBrightBits`. At the engine default of 2 the doubled light clips (track 255,72,56, seats cyan). At 1 (the user's j.cfg) it is right (track 145,38,30). V-09 was measured at 1, so its light at the default gives these right numbers.
  - The map is back to the V-09 light (sun 30, skylight 56, ambient 24), tuned for the default. Players with `r_mapOverBrightBits 1` see every map at half brightness, this one too.
  - Still needs eyes on Titan at the default of 2.
- **V-10 (in the map, needs eyes):** sun 60, skylight 112, `_ambient` 48, twice V-09. Measured on the BSP: median lightmap byte 24→48, p90 73→143. The sunlit ground is about byte 60, under the cap of 127, so the track should come out near 150,40,30 on screen. Check on Titan after R-01 that it looks sunny and that sand and seats don't clip. The brief was: after R-01, raise the stadium's brightness (sun, skylight, ambient and tints) without saturating the lightmap. Then compare gl1 and gl2 again on Titan, also with `r_enablePostProcess 0`. Check the roof girders too.
- **V-09 brief (kept for history):** V-08's values are now in the map: sun 30, skylight 56, ambient 24, matte track tint on white, and tints of target ÷ light. Check on Titan that gl1 and gl2 now look alike: track red (~150,40,30), sand tan with visible lines, seats blue. Also check the stands under the roof (ambient 24).
- **V-05:** the O-01 and O-05 work in game: the red landing flag (model and height on the sand), the pit distance lines, how readable the rules and PB lines are in chat, and whether resending the intro banner flickers.

## O-38 Every event in the rotation; pctime only under CPM — done

The user asked for the new events in the rotation. `oly_playlist` (256 characters, 32 entries) could not hold 39 names, so:
- Each word of `oly_playlist` is an event, a category (its events, in table order) or `all`; an event named twice plays once. `OLY_MAX_PLAYLIST` is 64. Default `all`, with `oly_rotation category` interleaving the families.
- Event field `.physics`: the rotation picks it only under that `oly_physics` (`oly_event` still starts it). `pctime` is `cpm` (decision 2 of O-37, the simple option: a lower VQ3 wall is still open if wanted).
- smoke.sh: `oly_playlist plasma` with three `oly_next` plays the three climbs under CPM and never `pctime` under VQ3.
- `oly_playlist` is CVAR_ARCHIVE: a server whose config already has the old list keeps it until reset (`reset oly_playlist`).

## O-39 Solo view per event — done (needs two humans on Titan, below)

The user, on a LAN server: in `flickrail` everybody stands on the same spot at the flag, blocking each other and the targets. During the round each player should see only themselves (and their own targets, already so since O-34): no other players, no other rails. Set at the start of the round and undone after it, as a general mechanism for per-round tweaks.

### Done

- **Event field `.view`** (`olyEvent_t`): `OLY_VIEW_SOLO_PLAYERS` (others' player entities and their events: steps, jumps, fire and pain sounds, the spawn flash), `OLY_VIEW_SOLO_SHOTS` (others' shots: rail trails, LG bolt and impacts, bullet and shotgun impacts, rockets, plasma, grenades and their bounces and blasts); `OLY_VIEW_SOLO` is both, and the only value the tables use. Defined in g_olympics_marks.h. Not a scoring rule: no `.version` bump, no record key change.
- **Round settings** (`OLY_RoundSettings`, g_gametype_olympics.c): the one place for what an event changes during its round. Applied in `OLY_StartIntro` before the respawns (so the spawn flash is hidden too), undone in `OLY_FinishActive` at the podium; and `OLY_RunFrame` calls it every frame with the event whose round is live (intro, practice or competition, no intermission; else NULL), so whatever else ends a round (another `oly_event`, oly_next to idle, nobody left, the intermission, a combined event's leg podium) undoes it in the same frame. `OLY_Shutdown` undoes it at map change; `OLY_Init` starts from nothing. Log: `Olympics: view solo on <event>` / `Olympics: view off <event>`; `oly_status` adds `, view solo, N hidden`. Later per-round tweaks go in that function (its comment says so).
- **Who sees whom** (g_oly_generic.c, section View): O-34's approach. The server sends an `SVF_CLIENTMASK` entity to the viewers whose view (playerState `clientNum`: themselves, or the player they follow) is in the mask, so the mask follows a spectator's follow target by itself. The mask is the owner's bit plus the **free spectators'** bits (`OLY_SoloMask`, pure): a spectator following nobody (or a player waiting out a heat round) sees everyone, as without the view; refreshed every frame (`OLY_ViewFrame`), so a player who joins or starts following mid-round is covered on the next frame. A playing client sees only itself; a follower sees exactly the followed player, their shots and targets. Over 32 slots (where the mask would stop the server) the O-34 fallback: `SVF_SINGLECLIENT` owner, so players still see only themselves but spectators see nobody (followers have the first-person view).
- **Players' own events.** The game sends a player's predictable events (steps, `EV_FIRE_WEAPON`, jumps, pain) to the others as a temp entity flagged `SVF_NOTSINGLECLIENT` (`SendPendingPredictableEvents`): they do not ride on the player entity, so hiding the entity alone would leave the sounds. That entity is switched to a mask of the free spectators only (the owner and the followers have the events from the playerState); over 32 slots, `SVF_NOCLIENT`.
- **Shots.** `OLY_ShotBegin(client)` / `OLY_ShotEnd()` around `FireWeapon` (g_weapon.c) and around `G_RunMissile` for each missile (g_main.c); `G_InitGentity` (g_utils.c) tells the view code about each entity made in between, and at the end the temp entities and missiles among them get the owner's mask. Entities their maker already addressed (a target's hit burst, damage plums, a target popping up) are left alone. Missiles keep their mask for their whole flight and their blast (it is an event on the missile itself). Nothing happens unless the round's view has the shots flag, so outside the Olympics nothing changes.
- **Blocking.** The Olympics already set `pmove_noPlayerClip 1` (`OLY_Init`; missiles skip players too), so hidden players pass through each other and cannot push anyone off the flag. Nothing to add.
- **Leaving.** `OLY_ClientDisconnect` puts the player entity's flags back before the slot is reused; a reused client slot is cleaned in `G_InitGentity` too.

### Which events

| Event | View | Why |
|---|---|---|
| `flickrail`, `skeet`, `lgtrack`, `rocketmove`, `raildist`, `flyingtarget` | solo | everyone on one shooting spot (`.startFlag`), individual, own targets; others block the view and their rails cross yours |
| `runrail` | solo | individual against the clock in one lane with own targets; others' bodies and rails in the lane get in the way |
| `rjlong`, `rjdouble`, `pcheight`, `pctime`, `pcledges`, `gjplatform` | solo | everyone at one flag or wall foot; others' rockets, plasma and grenades are noise and hide the wall and the field |
| `gjlong`, `rpcombo`, `rjtunnel` | solo | one start box or run-up, individual; others' explosions in your lane |
| course events (`timetrial`, `sprint`, `hurdles`, `run`, `bhopcurve`, `slalom`, `obstacles`, `iceline`, `icecircuit`, `platforms`) | off | races: seeing rivals is part of it (sprint heats side by side) |
| movement jumps (`longjump`, `strafejump`, `padjump`, `circlejump`, `rampjump`, `trampoline`, `drop`, `strafe`) | off | no weapons and nothing to aim at; others pass through you, so a shared start blocks nothing |
| `rjhigh` | off | no station: players spread anywhere, no shared spot |
| `icefall` | off | elimination: you must see who is still standing |
| `relay`, `teamtrial` | off | team events: you watch your team-mates |
| `pentathlon` | per leg | each leg is its own event, with its own view (`flickrail` and `rjlong` solo) |

### Tests

- `OLY_SoloMask` and `OLY_SoloSeenBy` (pure, g_olympics_marks.h) in `tests/olympics_records_regression.c`: the owner sees themselves, another player does not, a follower sees the followed player and not another, a free spectator sees everyone; a player's own event reaches only the free spectators; no free spectators; slot 31; over 32 slots. Shown red once by a mutation (own events to the owner too).
- smoke.sh: `solo_events` lists the events with the view. Every round with nobody (`rounds`, now with `flickrail:clock`; `rjlong:next` already there) wants `Olympics: view solo on <event>` at its start for those events and no view line for the others, and `Olympics: view off <event>` by its podium. The bot step, for each aim event with a pilot (all solo): during the round `oly_status` says `view solo, 2 hidden` (both bots hidden from each other), the podium logs `view off` and `oly_status` there has no view.

### Needs two humans on Titan

- Two players on `flickrail`: neither sees the other, nor the other's rails, impacts or spawn flash, nor hears their steps or shots. Same on `rocketmove` and `rjlong` (rockets and blasts) and `pcheight` (plasma).
- A third client as spectator: `follow` one of them: you see only that one, their rails and their targets; switch to the other: now only the other. Free flying (no follow): you see both and their shots, not their targets.
- The podium: everyone sees everyone again. `oly_event flickrail` in the middle of a round of `skeet`, and a course event after `flickrail`: no one stays hidden.
- Someone joining mid-round, and someone leaving and another taking the slot: the new player is hidden from the others and sees only themselves; the newcomer to the slot is visible on a normal round.
- The cgame on a hidden player: any leftover (a shadow, a name over the head with `cg_drawCrosshairNames`, the LG beam, a gib) would mean something rides outside the player entity.

### Left open

- Over 32 slots spectators see nobody in a solo round (the server cannot mask those client numbers). A server change (a mask over more bits) would lift it; not needed for the LAN.
- A dead player's body (`CopyToBodyQue`) copies the hidden player's flags: it shows only to its owner and sinks as usual. Only `drop` hurts players, and it has no view.
- Chat and the scoreboard still name everyone (they are not entities).

## O-40 Phase countdown and Olympics scoreboard — done (needs eyes on Titan, below)

The user, on a LAN server: a countdown of the current phase in the top-centre box (where race shows "LAST TIME"), and a TAB scoreboard with the round's ranking, marks with units, places and PBs; points per leg in the pentathlon, teams in team events.

### Done

- **Phase end in `CS_OLY_CUR`.** `OLY_FormatCur` (g_olympics_marks.h) has two more fields after the title: `end`, when the phase ends on the server clock (`level.time`, the clock of the cgame's `cg.time`), 0 for none, or minus the time left while the game is paused (it stands still, so it is sent once); and `heat`, `heat/heats/running` in a heats competition, where `end` is the heat's own clock (to GO, then to the heat's end). `OLY_PublishCur` still sends only on change, so the cost is one configstring per phase (and per heat). `oly_next` and `oly_event` now publish at once, not on the next frame. A cgame before O-40 ignores the extra fields; a server before O-40 sends none and the HUD shows no countdown.
- **Countdown in the HUD.** `CG_OlympicsCountdown` (cg_olympics.h): `INTRO 0:12`, `PRACTICE 0:42`, `COMPETITION 1:30`, `PODIUM 0:08`, `HEAT 2/3 GO IN 0:03` / `HEAT 2/3 0:14`, ` (PAUSED)`. Decision: all four phases get one (the intro and the podium say when the next phase or event starts; elimination shows the round's maximum). `CG_DrawOlympicsHud` (cg_draw.c) draws a translucent box at the top centre, sized to its lines and centred on x 320 in `WIDESCREEN_CENTER`: the countdown (scale 0.30; yellow from 10 s, red from 3 s, grey when paused, never coloured at the podium), the event line under it, the team line in a team event. The "off-centre box" the user saw was the stock HUD menu's race box (raceBackground/raceTimes), hidden since O-02; an older client still draws it.
- **Scoreboard.** Under Olympics the server answers a client's `score` with one more command for that client only, `olyboard "<board>"` (`OLY_SendBoard`, g_gametype_olympics.c), so it costs nothing while nobody holds TAB (the cgame asks once a second while it is open). The board (`OLY_FormatBoardHeader`, `OLY_AppendBoardRow`, `OLY_BoardPlaces` in g_olympics_marks.h; `CG_OlympicsParseBoard` in cg_olympics.h) is `1\flags\record\recordName\legs\curLeg\row...`, a row `place client mark pb team medal [points...] [name]`, ranked as the podium ranks (`OLY_CompareScores`, then who made the mark first). It has this round's entries (also those who left, by name), everyone playing with no mark yet (place 0, at the end), the PB per player (cached per client by key, player and round mark: `OLY_ClientPB` reads the player's file), the server record (verified, else the best unverified one, flagged), the team of each player in a team event (teammates share the team's place; no PBs, no record), and in the pentathlon the points per leg from the athletes so far plus the live points of the leg under way (from each one's round mark), sorted by total. Medals (1 to 3) only at the podium, with `OLY_AssignMedals` / `OLY_AssignTeamMedals` as the results give them. The command stays under the server's 1022-character cut (`OLY_BOARD_SIZE` 1000): rows that do not fit are left out (about 20 to 30).
- **Drawn by the cgame** (`CG_DrawOlympicsScoreboard`, cg_draw.c) instead of the race scoreboard menu (`score_menu_race`, which only knows times), as soon as the server has sent one `olyboard` (an older server keeps the race menu). Title from `CG_OlympicsHudLine`, a line with the countdown and `CG_OlympicsRecordLine`, columns `#` / `PLAYER` / `MARK (unit)` (`CG_OlympicsMarkHeading`; `TIME (s)`, `POINTS`) / `PB`; `TEAM` instead of PB in team events; in the pentathlon `PB`, then legs 1 to 5 (the current one in yellow) and `TOTAL`. Places as `1st`, `2nd`… (`CG_OlympicsPlaceText`), in gold, silver and bronze with a small bar when the row has a medal. Own row in blue, "(bot)", "(left)". Up to 22 rows, then "and N more". Between rounds: "Between events". The intermission board is still the race menu (Olympics never goes to intermission).
- **Console:** `oly_status` prints a second line, `olympics: oly_cur "<configstring>" at <level.time>`; `oly_board` prints the board a client would get.
- **Tests:** records regression: `oly_cur` round trip with end, heat, pause, empty title and an old server's string; the board round trip (header, rows, a row for who left with a name to clean, a combined event's points and total, teams and the unverified flag, the 1022-character limit, an unknown version, a bad row), `OLY_BoardPlaces` (individual and team), place texts. HUD regression: every countdown text (rounding up, past the end, pause, heats, no countdown cases, buffer cut), the mark heading and the record line.
- **smoke.sh:** after the whole rounds, `longjump` and `sprint` (only `longjump` with no station file) step through intro, practice, competition and podium with `oly_next`, and each phase's `oly_cur` must have that phase and an end 1 ms to 10 min ahead of `level.time`; the sprint's competition must have a heat (`[1-3]/3/[01]`) and an end under a minute. In the bot step, `oly_board` at the sprint's podium (two rows, 1st and 2nd, a time each, no medal for bots), at each team event's podium (teams flag, both bots in team 1, sharing 1st) and at the pentathlon's podium (five legs, each row's points adding up to its mark).

### Needs eyes (Titan, a client built from this branch on a server built from it)

- Screenshots of the countdown box in practice and in competition (centred, readable, the colour in the last 10 and 3 seconds), in the sprint (heat clock), and with the game paused.
- TAB in a normal event (marks with units, PB column, record line, medals at the podium), in the pentathlon (points per leg, the current leg in yellow, total order) and in a team event with 4 players or bots (teams, shared places).
- Widescreen: the box and the board sit in the middle of a 16:9 screen.

### Open

- The first TAB after joining shows the race menu for a moment, until the first `olyboard` arrives (the cgame does not yet know the server sends it).
- PBs are shown for verified and unverified players alike (the PB of the store the player's marks go to); with `oly_requireSteamAuth 1` and no Steam, there is none.
- No column for attempts or the gap to the leader; the board has room for them if wanted.

## O-41 Faster stadium compile — done (needs a Titan build)

vis took 4 min on the Mac and 9.5 min on Titan, and check.sh rebuilds the map on every run. The cause was not the brushes: q3map2 chops the world into 1024 unit blocks on x, y **and z** by default (`blockSize` in q3map2.h, forced splits in facebsp.cpp). This map is 510 x 645 m and 150 m high, so that alone made about 2000 clusters, most of them empty sky. The stands, roof, masts and girders were already detail (`kit.py` `prism` is detail by default); only 259 world brushes were structural, 171 of them basement props.

- **`"_blocksize" "1024 1024 0"`** in the worldspawn (`gen_stadium.py`): columns 1024 wide, no cuts in height. Same columns as before, so collision and culling still group brushes by column (the fullest leaf keeps 268 brushes, as before; the average empty leaf goes from 5 to 18, the merged sky). `"0 0 0"` would give 25 clusters; we kept the columns.
- **Detail:** the basement props (lava floors, the lava room's ledge, the colour platforms' steps, ledges and pillars, the ice platform, its jump pad) and the two outdoor ramps (ramp jump, obstacle course). `kit.ramp` takes `detail=`. Structural now: the hull, the ground slab, the basement rock and the lobby's ramp, 70 world brushes. They seal the map and the basement rooms. No leak. No hint brushes: the stadium walls are detail and nothing large hides the park, so there is nothing to gain.
- **Threads** (`build_stadium.sh`): q3map2 uses one thread per CPU on Linux, and 1 on macOS. Here `-threads 2` still crashes vis and light with a bus error, even though this q3map2 already asks for 8 MB thread stacks. It has no `-stacksize` option. `Q3MAP2_THREADS=N` overrides it. mbspc stays at 1: with `-threads 8` it writes the same .aas, byte for byte, in 40 s instead of 27 s. `BSPC_THREADS=N` overrides it. The script prints each step's time, and check.sh shows them.
- **`OLY_VIS=fast`** runs `vis -fast`. Neither check.sh nor the install build uses it: the full vis now takes under a second.
- The script now makes the outdir absolute. With a relative outdir, q3map2 did not find our shaders (`-fs_basepath $out/fs` after the `cd`), and the map came out with no sun.

Before and after, on the Mac (M-series, 18 cores, single thread, same flags):

| | before | after |
|---|---|---|
| portal clusters | 2185 | 479 |
| portals | 5960 | 840 |
| average visible | 61.8 % | 55.8 % |
| vis | 233 s | 0 s |
| bsp | 1 s | 1 s |
| light | 46 s | 35 s |
| mbspc | 27 s | 26 s |
| whole build | 5 min 40 s | 1 min 2 s |
| bsp after vis / after light | 4.6 / 8.5 MB | 3.8 / 7.8 MB |
| lightmaps | 58 | 59 |
| pk3 | 2.35 MB | 2.29 MB |
| .aas | 2740492 bytes | 2740492 bytes |

(mbspc's 27 s before comes from an earlier run; in the timed run it shared the CPU with another job and took 59 s.)

Check on Titan: `misc/olympics/stadium/build_stadium.sh` prints `using threads: q3map2 N` with N = nproc, and the step times. vis should take seconds. Write the light and whole build times here. If q3map2 crashes there with threads, `Q3MAP2_THREADS=1` is the fallback. Then check by eye that the basement platforms, the ice platform and the two ramps light as before (detail brushes can split faces differently).

## O-42 Longer run and rail, glass-shielded targets — done (needs eyes and hands on Titan, below)

The user asked for a much longer `runrail` lane with the targets spread out, so you have to run between them, and some targets behind glass that you can only hit once past them, turned round.

- **Lane** (`venues/range.py`, `RR_*`): 200 m (6400 u) from the start line to the finish, straight up the west plot (start `Y0 + 896`, finish `Y0 + 7296`, lane end 12 m past the finish, backstop behind it, 128 u inside the plot's north edge). It moved 16 u east (`RR_X = X0 + 1008`) so its west wall touches the long rail's backstop instead of overlapping it. Asserts: inside the plot, clear of the long rail and the walk, every target at least 64 u inside the lane walls, at most `OLYS_MAX_TARGETS`.
- **Targets:** 18 (`RR_TARGETS`, `(dx, dy from the start line, z, glass)`), one every 320-384 u, both sides, 48 to 300 u high; the last two 128 and 256 u past the finish, as before (hit them before you cross).
- **Glass:** 6 of them (every third, alternating sides; the last two glass ones close together before the finish) stand in a glass case open at the back (`_glass_case`): a front pane on the approach side, two side panes and a lid, 8 u thick, down into the floor. Inside 64 wide; the front 32 u before the target's centre, the open back 16 u past it, the lid 32 u above it, so the whole hit sphere (14) is inside. From anywhere before the open back a shot must cross a pane (no edge to rail through: the four brushes touch, nothing is open but the back). From the lane's middle the target shows through the opening from 96 u past the case (3 m); from the far side of the lane a little later. The cases stand 128 u or more off the middle (`|dx| >= 168` with the case), so the middle stays a clear run; they are solid (players run round them, as the bot does) and leave room between them and the lane walls too.
- **Shader** `textures/oly/glass` (`shaders.py`): solid (it stops players, rails and the hit test's `MASK_SOLID` trace in `OLY_ShotBlocked`), `surfaceparm trans` (does not block vis or light), a pale blue film at 35 % blended over the scene, colour halved for the overbright bit (O-20). No new image (stock `ct_cure/white.tga`).
- **Hit test:** unchanged. A rail is tested against the target's sphere and then traced (`MASK_SOLID`) from the eye to the point where it enters the sphere, so the glass blocks it; the game's own rail beam stops on the glass too. Rockets would also go off on it, but `runrail` is railgun only.
- **Rules:** `.version` 2 (old 64 m records reset), round 180 s (a run is 20-40 s plus the walk back). Brief, rules and howto say there are 18 targets, six in glass cases open at the back, and that you pass them and shoot back. The penalty stays 3 s per target still up at the finish, glass ones too (`OLY_AimRunRailPenalty`): hitting all 18 takes 17 reloads, 25.5 s, more than the 20 s of running at 320 u/s, so the best runs slow down or turn to shoot; a target left (3 s) still costs twice a reload, so shooting pays, and turning round past a case costs less than that. Regression: 1, 18 and negative counts.
- **Bot** (`AIM_BotRun`): runs down the lane's middle (steering to a point on the axis 512 u ahead) and, whatever way it looks, keeps full speed (forward and side moves from the angle between its view and the run, the larger one 127). It aims from where its eye will be when the command runs at the target it can see (a `MASK_SOLID` trace to the target's centre, within 1536 u) that is furthest back, since it is getting away, and holds fire once it has looked at it 350 ms (the view turns at once, so the shot goes where it looks). So it shoots the glass ones from behind once past them. With the visibility test taken out, its shots at a glass target from in front were all misses (the glass works). Under CPM and VQ3 it hits 13 or 14 of the 18 (the 1.5 s reload is the limit: one shot every 480 u) and leaves the last 4 or 5: 32.0-35.1 s. smoke.sh bounds 27-45 s.
- **Docs:** README (run and rail row, the venue line, the bots line, the version reset), the plan in range.py draws each case open to the north.

### Needs eyes and hands on Titan

- Run it (`oly_event runrail`, or the red pad in the lobby): how long does a good run take, all 18 hit? On paper about 26 s (reload-bound); with strafe-jumping the running is 13-16 s. Is 200 m too long, too short? Is the time right against the 3 s penalty?
- The glass: is it visible against the grass, the red lane, the sky and the white walls (35 % pale blue)? Too faint, too strong? Can you see the target through it while running in?
- Rail a glass target from in front, at every angle across the lane, and from just before its open back: every shot must stop on the glass (the beam ends there, no hit). Try the edges and corners, and jumping (the lid).
- Turn round past it: from the middle of the lane it should show through the opening from about 3 m past; from the far side a bit later. Is that comfortable, or should the case be shallower?
- Running round the cases at full speed: room enough on both sides? Does anyone get stuck on a corner?
- The two glass targets close together near the finish: fun or annoying?

## O-43 Plasma climb ledges: a wall with holes — done (needs hands on Titan, below)

The user, playing: `pcledges` was impossible, with no gap or place to climb through. The cause: the full width ledge at 8 m stuck out 1.5 m from the face, and a plasma climb hugs the face, so every climb hit its head under it. The 16 and 24 m overhangs had gaps; the 8 m ledge had none. The user's idea: a wall with holes to climb through, weaving left and right.

### The course (`venues/tower.py`, `PCL_*`)

- The same place and wall width: the west column (16 m, x -4448..-3936), face at y 12416, 8 m deep block.
- **Six floors**, one every **5 m** (tops at 5, 10, 15, 20, 25, 30 m; 1 m slabs, so **4 m clear** between floors). They stick out **6 m** from the face, across the whole width. The top floor is flush with the wall's top: that is the finish (the station's mark, 1 m onto the wall's top, as before; `OLY_ClimbCheck` takes any ground at that height).
- **One hole per floor**, **4 × 4 m** (128 × 128 u), against the face, its centre **3 m west** of the middle on odd floors (1, 3, 5) and **3 m east** on even ones (2, 4, 6). Hole centres are 6 m apart sideways; between the two columns of holes 2 m of floor stays solid, so the floor under a hole is always solid and a failed climb lands back on the floor it left. A player is 1 × 1 m (32 u), 1.75 m tall (56 u): 1.5 m of margin each side in a hole, 2.25 m of headroom over a standing player between floors.
- **Playerclip** round the sides and the back as before, and now also **in front of the floors** from the first floor's underside up: bolts go through clip, players do not. Without it a skilled CPM player could climb round the front edges of the floors like stairs and skip every hole. So the only way up is through the holes; you can't fall off the front either, only down a hole.
- The start flag is 2 m in front of the first floor, under the open sky (the clock starts on moving off it, as in `pctime`).
- The svg plan draws the floors and the two columns of holes (blue: odd floors, red: even).

### Scoring

Time to the top, unchanged (`OLY_ClimbTimed`, no new rule): the clock starts when you move, jump or fire at the flag and stops standing on the top floor. Back on the ground after getting 2 m off it is a foul; dropping to a lower floor is not (the clock runs on). 2 minutes. `.version` 2, so the version 1 marks (on the impossible wall) are not ranked against these. The texts say six floors, the holes, west then east, and the howto: "Plasma up the face through a hole, then slide sideways to the next one."

### Feasibility, with the presets' numbers

A point-blank bolt on the wall by the feet: knockback = int(splash 15 × `g_knockback_pg_self`) (the full 15 when the blast touches the bbox), velocity = knockback × `g_knockback` 1000 / 200, about 95 % of it up (the push points from the blast to the player's centre, plus `g_knockback_z_self` 24). `weapon_reload_pg` 100: ten bolts a second. Gravity 800.

| | VQ3 | CPM |
|---|---|---|
| knockback per bolt | 15 × 1 = 15: 75 u/s, ~71 up | int(15 × 1.3) = 19: 95 u/s, ~90 up |
| splash radius | 20 (miss by a few units and it drops fast) | 32 |
| per second, against gravity 800 | 710: net -90 u/s² (the climb slows down) | 900: net +100 u/s² (it speeds up) |
| from a standing jump (270 + the first bolt on the floor) | 270² / (2 × 90) ≈ 405 u (12.7 m) from the jump alone; more with the first bolt on the floor | no limit |
| one 5 m stage (160 u, standing origin to standing origin) | about 0.65 s, a third of the reach | about 0.5 s |
| measured, bot (`pcheight`-style climb from standing, 70° down) | peak 14.8 m | 74 m in 5 s |
| measured, bot, one stage | 261 u/s after the jump, 208 u/s 0.6 s later: 5 m done with 200 u/s to spare | 300 → 350 u/s |

Sideways: the next hole is 6 m from the last (at least 3 m of travel from inside one hole to inside the next). On a floor you walk it (320 u/s, about 0.5 s). In the air, CPM's air control makes a pure sidestep slow (about 35 u/s: PQL's strafe wish speed 35, O-26), but forward plus sideways is plain air acceleration (320 u/s² along the diagonal), and turning to the side and pressing forward is faster still; VQ3 has 320 u/s² either way. So "slide sideways while climbing" is a skill shortcut, not a must: the floors are always there to land on. Leaving a hole at the top needs 1.5 m sideways (or 3 m back from the face) before you fall back through it; the hole's side next to the next hole is the natural way.

Both physics can do it, so no `.physics`: `pcledges` stays in the VQ3 rotation (smoke's O-38 step already wants it there).

### Bot pilot (`OLY_BotPlasmaLedges`, `g_oly_ev_weapon.c`)

To the flag, still, then for each floor: walk to the wall under the next hole, 1 m from its centre towards the hole after, slowing down near it, and stop there (VQ3 has no air control: a bot that jumped while still walking drifted out of the column and gave up); face the wall, look 70° down, jump, hold fire and forward, a little sidestep to keep to the spot; feet 8 u over the next floor: stop firing, turn to the next hole's side and run forward onto the floor. Off the spot it never fires (a late bolt kicking it up off a floor used to start a climb in the wrong place). The floor it is on comes from its height: `OLY_LedgeFloor` and `OLY_LedgeHoleSide` (`g_olympics_marks.h`, tested in `TestWeaponEvents`). The geometry is in `OLY_PCL_*`, matching `PCL_*` in tower.py.

Result, two bots, three attempts each, every floor at the first try: **VQ3 11.1-11.3 s, CPM 10.1-10.3 s**. `smoke.sh` runs it in the weapon bot step (`bot_weapon`), bounds 8.5-14 s in `bot_bounds`.

### Needs hands on Titan

- Play it under both physics: the first climb from the flag, each hole, leaving a hole at the top onto the floor, the 6 m walk or slide to the next hole, the top. Is 5 m per stage too easy in CPM, or right for VQ3? A good human should beat the bots' 10-11 s.
- Try to cheat: climb round the front of the floors, the sides or the back (the clip should stop you); jump from a floor to the one above without the plasma (4 m clear: you should not reach it).
- Try the weave without landing (CPM): through a hole, slide to the next one under the floor above, up through it.
- Look: the holes from below (light through them) and from above, the slabs' white sides, the wall's 2 m bands behind the floors.

## O-44 Slide lap: one lap round the stadium on a slick floor — done (needs hands on Titan, below)

A speed race: one full lap of a closed slide track round the outside of the stadium. The floor is slick as on defrag's slick maps (`surfaceparm slick`): no friction, and you **gain speed by strafing on the ground while you slide**, as with air strafing, without jumping. That is the event. Event `slidelap`, title "Slide lap", category `course` (so it is in `all`), lower time wins, gauntlet, round 240 s.

(A first version was ice: a frozen look and "slick lap" texts. The user clarified it is a slide floor, not ice: new look, name and texts, and a track tuned for slide-strafing.)

### Slide-strafing under VQ3 and CPM

- On slick ground `PM_WalkMove` skips friction and accelerates with `pm_airaccelerate`: a global 1.0 that `PM_SetMovementConfig` never changes. PMF_PROMODE (CPM) changes air accel, air control and strafe accel, all of which apply only in the air. So the slide is the same under both presets, and gains speed under both. Nothing in the Olympics physics needs fixing, and `.physics` is unset.
- Measured with the game's own pmove: `misc/olympics/stadium/slidesim.c` (new, built like `jumpsim.c` with a slick floor) runs a bot that picks the best keys and view angle each 8 ms command, from 320 u/s:

| 8 ms commands, from 320 u/s | 5 s | 10 s | 20 s | distance in 20 s |
|---|---|---|---|---|
| slide (no jump), VQ3 and CPM alike | 1057 | 1459 | 2036 u/s | 27766 u |
| hop (jump held), VQ3 | 883 | 1206 | 1673 u/s | 23014 u |
| hop (jump held), CPM | 920 | 1260 | 1751 u/s | 24031 u |

  Jumping never beats sliding (each jump and landing costs more than CPM's air accel 1.1 gives back), so the event needs no rule against jumping. The texts say not to jump.

### The track (`venues/slide.py`)

- **Where:** round the outside of the bowl, on the plaza between the facade and the map's sky walls, following the bowl's own oval (rings at a distance r from the segment ±`HALF_STRAIGHT`). 20 m wide, from r 4800 (`R_WALL` + 160, clear of the pilasters) to 5440: two 144 m straights and two wide bends (radius 150 to 170 m), long enough to keep gaining speed all the way round. The outer wall is 400 u inside the east and west sky walls and 592 u inside the south one, and clear of the park's walk to the north. It touches no arena and no other event's lane. Above the stands was the other option, but the walkway behind the top row is 6 m wide with the rail, masts and stays on it: no room for banking or walls.
- **Length:** anticlockwise (like the stadium's races), start line to finish along the centre line: **40890 u = 1278 m**; about 1218 m hugging the inside.
- **Look** (`shaders.py`, all `surfaceparm slick`): a smooth charcoal track `textures/oly/slick`, four 5 m lanes in yellow lines (`oly/slick_lane`), white edge, start and finish lines (`oly/slick_line`), and rows of yellow chevrons across the straights pointing the way round (`oly/slick_chevron_e` and `_w`: one generated image, `textures/oly/slick_chevron.tga`, its s flipped for the west-bound straight; 64 u a chevron, so the rows are whole). Every mark slides too: a mark with grip would brake whoever crosses it. On the straights the marks are cut flush into the floor; on the banked bends they lie on it as nonsolid strips 1 u thick (`oly/slick_lane_mark`, `oly/slick_line_mark`), because cutting them in made bspc take twice as long (74 s instead of 34).
- **Banked bends:** each bend is 32 segments; the outer edge rises 352 u over the 20 m (about 29°, normal z 0.88, walkable), eased in and out over 8 segments on a cosine so the bank's creases stay small. Each segment is one flat quad, or two triangles where the bank changes. A fast slide rides up the bank instead of grinding the outer wall. No ramps: nothing to jump from.
- **Walls:** a 2 m inner wall and a 3 m outer wall (above the floor's edge, flat-topped per segment), with playerclip over both up to about 24 m above the floor: no way off, no shortcut.
- **Start and finish** on the south straight, facing east: a 3 m concrete start box (grip, so players can stand still; the time trial's rules, `back` 96) behind the start line at x -1024, and 12 m of concrete run-off in front of the box. The finish line is just before the run-off (x -1520), and finishers stop on the concrete (friction 6 takes 6 u/s off per unit run, so 15 m stops 2880 u/s). A lap is the oval less those 15 m; the racing part is slick from end to end.
- **Checkpoints:** 21 gates in the station file, each spanning the whole track width, so a player on the track can never go wide of one: 2 on the south straight, one each 22.5° round each bend (on the bank, at the centre line's height, ±512 u), 3 on the north straight. A gate only counts crossed forwards and in order (`OLY_GateStep`); a missed one is a foul.
- **Pads:** a purple `oly/pad_slide` pad in the lobby (x -3776, y 672, beside the park's) lands in the start box; one back to the lobby in a bay off the outer wall by the run-off.
- **Floodlights:** the bowl's four towers stood on the diagonals at `R_WALL` + 512, on this ring; `bowl.FLOOD_D` moves them to `R_WALL` + 1184, outside it.
- **Compile:** every new brush is detail; no `_blocksize` change. On the Mac (q3map2 single threaded): bsp 1 s, vis 1 s, light 31 s, bspc 34 s.

### The rules (`code/game`)

- `olyEvent_t.lap` (new): a closed lap. Its finish (the station's mark) is at or behind its start, so the station is used when it has 2 gates or more, instead of the usual "mark at least 64 u ahead" (`OLY_EventStation`; `oly_place` says so). In a run, coming back behind the start line voids the run only before the first gate (`OLY_CourseFrame`): after it, half the lap lies "behind" the start line's plane, and the gates keep the order instead. Going round backwards crosses every gate backwards (none counts), and crossing the finish forwards after a U-turn misses every gate: a foul.
- Otherwise the generic timed course (`OLY_TimeTrial`): armed standing still in the box, the clock from the start line to the finish line, interpolated.
- **No solo view:** like the other races. Players pass through each other, and the start box is the whole 20 m width (spawns spread across it), so nobody blocks anyone.
- **Texts:** brief "Slide round the stadium; strafe on the floor to speed up."; rules: the checkpoints, back over the start, the floor has no grip and you strafe as you slide along it to speed up, no jumping needed; howto "Never jump: strafe on the floor, mouse and A/D together, to gain speed."

### The bot (`OLY_BotSlideLap`)

On slick ground, running straight at a gate leaves the speed at 320 and any sideways drift in place, because nothing takes it off. So the bot slide-strafes. Past 280 u/s it wishes at `OLY_SlickStrafeAngle` off its velocity: the velocity's part along the wish is kept at 0.94 × 320, so each frame adds a full step. It picks the side of where it wants to go: the next gate, or the one after within 768 u. Up to 1100 u/s that gains speed; from 1100 it only turns (90°), and past 1150 it sheds a little. It never jumps. After a lap it walks back from the run-off into the box and goes again. Stopped elsewhere on the slick floor, it brakes with `OLY_SlickBrakeMove` (the forward move that takes just this frame's speed off, so it ends still instead of sliding back) and goes back to the start. The records regression checks both helpers (TestBotPilots).

Measured (smoke, two bots, no fouls): **41.3–41.4 s under VQ3, 37.4 s under CPM**. `smoke.sh` runs it with the O-29 course pilots and wants 32–48 s. With a 900 u/s cap on the first (22°) bank, both physics gave 44.6 s; the gap at 1100 suggests the bot leaves the ground for moments at the bank creases, where CPM's air control helps a forward-only wish. That is not verified.

### Needs on Titan

- Play it under both physics: the start off the concrete, slide-strafing on the straights, the banks at speed (ride them high; do the eased transitions throw you in the air?), the walls (does anything catch, any gap at the bend and straight joins?), the run-off stopping you, the pads both ways.
- Try to cheat: over the walls (the clip should stop you), back over the start and round, the finish line from the wrong side. Try jumping: it should be slower.
- Look: the charcoal floor, the lanes, the chevrons (pointing the way round on both straights), the bends' raised lines (no z-fighting?), from the track and from the stands' roof edge; the moved floodlights.

## O-44b Slide lap: a slide floor that accelerates, not ice — done (needs hands on Titan, below)

Played on Titan, the slide lap felt like ice: you slid, but strafing hardly built speed. The user: "It's the floor that slides but accelerates. It's typical of some slide race maps, but it isn't ice." (A first try at Quake Live's crouch slide was dropped before any change: it is a floor property, not crouch slide.)

### Why plain slick felt like ice

- The track was already slick where it matters: the built BSP gives `textures/oly/slick`, `slick_lane`, `slick_line` and both chevrons `SURF_SLICK` (0x2), and the bends' `*_mark` strips are nonsolid (no contents, never the ground).
- On slick ground `PM_WalkMove` skips friction and accelerates with `pm_airaccelerate`, a constant 1 that neither preset nor any `pmove_*` cvar changes (`pmove_AirAccel` is the air's, and PMF_PROMODE resets it anyway). With accel `a` and wish speed 320, the best strafe adds about `2·a·320²` to speed² each second: speed grows as the square root of time, 320 to 1459 u/s in 10 s. Slow, and it reads as ice.

### The slide floor (`bg_pmove.c`, shared by game and cgame)

- New pmove settings `pm_slickAccel` and `pm_slickAccelSpeed`, cvars `pmove_SlickAccel` and `pmove_SlickAccelSpeed` (default 0 and 0: Quake Live's slick, nothing changes). When `pm_slickAccel` is above 0, slick ground (not crouched, not knockback on a normal floor) accelerates with it instead of 1 while the horizontal speed is under `pm_slickAccelSpeed` (0: always), and with 1 past it. Friction stays 0, so holding forward and looking ahead gains nothing: speed only comes from strafing.
- **Prediction:** both cvars are `CVAR_GAMERULE_PMOVE`, in `pmoveInfoCvars`, so `G_SendPmoveInfo` puts them in `CS_PMOVEINFO` when they change, and `CG_ParsePmoveParams` sets them in the cgame's copy of bg_pmove (absent, as from an older server, they go back to 0). Same code, same values on both sides.

### Numbers (`misc/olympics/stadium/slidesim.c`)

New modes and arguments: `slidesim <vq3|cpm> <slide|hop|w|wturn> [seconds [slick accel [up to speed]]]`; `w` holds forward looking along the velocity, `wturn` holds forward and turns the mouse the best way. The bot picks the best keys and view each 8 ms command, from 320 u/s. VQ3 and CPM give the same numbers on the floor (CPM changes only the air), so one row each:

| from 320 u/s | 1 s | 3 s | 5 s | 10 s |
|---|---|---|---|---|
| slide, plain slick (accel 1, before) | 553 | 844 | 1057 | 1459 u/s |
| slide, accel 3 | 841 | 1383 | 1765 | 2472 |
| **slide, accel 4 up to 2000 (the event)** | **951** | **1583** | **2007** | **2243** |
| slide, accel 4, no limit | 951 | 1583 | 2025 | 2840 |
| slide, accel 10 (walk accel) | 1434 | 2438 | 3131 | 4404 |
| forward only, looking ahead (accel 4) | 320 | 320 | 320 | 320 |
| forward only, turning the mouse (accel 4) | 951 | 1582 | 2006 | 2243 |
| hop (jump held), VQ3 / CPM | 488 / 502 | 713 / 741 | 883 / 920 | 1206 / 1260 |

Accel 4 meets "1500+ in 3–4 s of good strafing" (the sim's strafing is perfect, so a player takes a little longer); 10 was a wall of speed in a second. The 2000 u/s limit keeps the bends (radius 150–170 m, a 29° bank holds a slide at about 1500 u/s) and the 15 m concrete run-off (stops 2880 u/s) in reach; past it the floor gains as plain slick. Forward with mouse turning gains as strafing does, as in the air: in Quake movement any wish at the right angle to the velocity accelerates.

### The event (`g_oly_ev_course.c`, `g_gametype_olympics.c`, `g_olympics_physics.[ch]`)

- `olyEvent_t.slickAccel` and `.slickAccelSpeed` (new): `slidelap` has `OLY_SLIDE_ACCEL` 4 and `OLY_SLIDE_ACCEL_SPEED` 2000. Only it: the ice events (`iceline`, `icecircuit`, the rink) keep plain slick (the bots' 100 m on ice stays at 9.8 s).
- **Round settings** (`OLY_RoundSettings`, O-39): set with the round (intro, practice, competition) through `OLYP_RoundSlick`, back to 0 at its podium or whatever ends the round, and before the preset's restore at shutdown. Both presets pin the two cvars to 0, so no other round has them and the factory's value comes back at map end.
- **Records:** `.version` 2, so the slow slick's times start again. The two cvars are round rules (`olyRoundRuleCvars`): an event's key hashes the values its own round sets (`OLY_EventRulesHash`), only when not 0, so every other key is unchanged (`cpm-aceb1838` stays as it was; slidelap is `#r2-cpm-11c9391b`), and `oly_top slidelap` during another round finds the right board. A mark is saved only while the server's live values match the key's (`OLY_ComputeRulesHash`, `OLYP_LiveRulesHash`): an admin changing them mid-round saves nothing. The records regression accepts preset cvars that are round rules pinned to 0.
- **Texts:** brief "Round the stadium; strafe on the slide floor to gain speed."; rules: the slide floor is slippery but fast, strafe on it and you gain speed quickly, no jumping; howto "Holding forward alone does nothing: strafe, mouse and A/D together."

### Track and bot

- The floor stays `surfaceparm slick` (its look, R-06's textures, unchanged); the acceleration is the round's, not the surface's. The geometry is unchanged: banks and walls were built for speed, and the limit keeps the top speed near 2000.
- The bot still strafes up to 1100 u/s (it only needs to finish; reliable round the bends), so it gets there sooner. Its brake (`OLY_SlickBrakeMove`) takes the floor's accel into account, or it would overshoot four times over. Measured (smoke, two bots, no fouls): **35.7–36.3 s VQ3, 35.8 s CPM** (was 41.3–41.4 and 37.4). `smoke.sh` wants 30–43 s.

### Needs on Titan

- Play it under both physics: does strafing feel like a slide map (fast build-up, still slippery)? Is 4 right, is 2000 the right limit? The bends at 2000 (ride the bank, strafe in), the run-off stopping you.
- The ice events right after: still plain slick, no leftover acceleration.

## O-45 Tunnel races: one lap underground with plasma, rockets or the BFG — done (needs hands on Titan, below)

A wide, high tunnel under the slide lap that circles the whole stadium underground, and three races of one lap in it, a weapon each. Events `tunnelplasma` ("Plasma tunnel race"), `tunnelrocket` ("Rocket tunnel race") and `tunnelbfg` ("BFG tunnel race"), category `tunnel` (so they are in `all`), lower time wins. One table entry each in `olyEventsWeapon` (`g_oly_ev_weapon.c`), sharing one frame, one push rule and one bot pilot; the station is `tunnelrocket`'s, and the other two play on it (`.stationName`).

### The tunnel (`venues/tunnel.py`)

- **Where:** right under the slide track, on the same oval and radii (r 4800 to 5440 from the segment ±`HALF_STRAIGHT`): **20 m wide, 16 m high** (512 u), the floor at z -1312 (41 m under the grass). Its ceiling's top meets the underside of the map's hull floor (z -768), so it lies below the basement (z -704 to -64) and shares no space with it or anything else underground. It has its own shell, structural so it seals: floor, ceiling and both walls, 32 u thick, one prism of each per segment (each straight cut where its floor changes, 24 segments a bend). The lobby's pad is the only way in.
- **Length:** anticlockwise like the slide lap, start line (x -1024 on the south straight, facing east) to finish (x -1520) on the centre line: **40890 u = 1278 m**, the slide lap's.
- **Raised sections:** four, each a step up of **4 m** (128 u) across the whole width, then a 4 m drop back down: on the south straight from x 256 to 1536 (40 m), on the north straight from x 640 to -640 (40 m), and round the apex of each bend (30°, 4 segments: 84 m at the centre line). A jump (about 1.4 m) does not reach a top: you plasma climb the face, or rocket or BFG jump onto it. Detail brushes; the faces are caution stripes. 4 m keeps them easy under VQ3 too (a VQ3 plasma climb from standing reaches about 14 m, see O-43). The ceiling stays 12 m over the tops.
- **Look:** diamond plate floor (`base_floor/diamond2c`), concrete walls with a blue trim (`base_wall/concrete_darktrim_blue`), dark concrete ceiling, smooth metal tops (`base_floor/clang_floor`), a concrete start box and run-off. A row of lamps down the middle of the ceiling, one each 576 u (18 m, 64 in all): a point light (3000) 2 m under a 2 m panel of `oly/tunnel_lamp`, a new fullbright shader with no light of its own (`nolightmap`, so no surface lights for q3map2 to trace), and small lights over the start and finish lines. The tunnel's lightmaps average about 90 to 130 (of 255) on its floor and walls, against 53 on the basement's floor and 65 on the grass.
- **Start and finish:** as on the slide lap, a 3 m start box (`back` 96) behind the start line and 12 m of concrete run-off behind it; the finish line is just before the run-off. White nonsolid strips mark both lines.
- **Checkpoints:** the slide lap's 21 gates at the tunnel's radii (2 on the south straight, one each 22.5° round each bend, 3 on the north straight), each across the whole width and, at ±512 u from 4 m up, its whole height.
- **Pads:** a new orange `oly/pad_tunnel` pad in the lobby (x -3776, y 896, beyond the slide lap's) lands in the start box; one back to the lobby in a bay off the outer wall by the run-off.
- **Compile:** the shell is about 235 structural brushes, the rest detail; no `_blocksize` change. On the Mac (single threaded): bsp 1 s, vis 0 s, light 32 s, bspc 35 s, 68 s in all, as before O-45.

### The rules (`g_oly_ev_weapon.c`)

- The slide lap's course rules (`.lap`, `OLY_CourseFrame`): armed standing still in the box, the clock from the start line to the finish line, every gate in order and forwards (a missed one is a foul), back over the start voids a run only before the first gate.
- **Loadout:** the event's weapon (and the gauntlet), infinite ammo, and **no self damage**: own shots push and cost no health (`OLY_AbsorbSelfDamage`, as in `rjhigh`), so nothing kills and nothing needs refilling. Falls do not hurt. Only own shots of the event's weapon may push (`.pushOk`); any other push is a foul.
- **Both physics:** no `.physics`. VQ3's plasma pushes less than gravity on a long climb (why `pctime` is CPM only), but a 4 m face is well within it; the BFG is the same under both (its cvars are in neither preset).
- **Solo view** (`OLY_VIEW_SOLO`): with infinite rockets and BFG shots the whole field's projectiles and splash would fill the tunnel.
- **Round times:** 300 s plasma (the slowest bot lap, VQ3, is about 97 s), 240 s rocket and BFG.
- **Texts:** briefs "One lap underground; plasma climb up the steps.", "One lap underground, rocket jumping up the steps.", "One lap underground, BFG jumping up the steps."; rules: the box, the checkpoints, the four 4 m steps and the weapon, infinite ammo, no self damage, back over the start, a missed checkpoint; howtos: at a step jump and fire at its face by your feet (plasma), jump and fire at the floor behind you at every landing (rocket, BFG).

### The bot (`OLY_BotTunnel`)

Armed standing in the start box like the slide lap's bot; on the run it heads for the next gate, or the one after within 768 u. A trace like the hurdles' (`OLY_TunnelStepAhead`: the player's box from above step height, a face across the way only, not the walls) finds a step's face ahead.

- **Rocket and BFG:** at every landing with the weapon ready, rjtunnel's rocket jump: back turned, looking 50° down, jumping and firing. With a face within 112 u, a jump straight up instead: facing the way, looking straight down, firing at its feet, holding forward onto the top.
- **Plasma:** a boost along the way: back turned, running backwards and firing at the floor behind its feet (85° down), never jumping. Each bolt pushes it on: about 2.5 times a run's speed under CPM and 1.4 times under VQ3 (pitches from 80 to 88 alike; jumping as well was no faster). At a face it plasma climbs like the `pcledges` bot: facing it, 70° down, jumping, firing and holding forward until it lands on top.

Measured (two bots, no fouls): **plasma 49.1–52.4 s CPM, 85.0–96.5 s VQ3; rocket 41.0–41.1 s CPM, 55.7–56.2 s VQ3; BFG 44.2–44.3 s CPM, 50.0 s VQ3.** A plain run would take 128 s. `smoke.sh` runs the three with the course pilots (150 s each at most) and checks the bounds; not in the Steam config run, which tests the configs and would take 3 minutes longer. The smoke engine's cap goes from 600 to 900 s.

### Trade-offs

- The tunnel is under the hull's floor rather than carved out of the basement's rock: the rock's `fill()` cuts rectangles, and an oval ring through it would have split it into many more brushes, and the basement's ceiling height (20 m) was more than needed.
- Same oval as the slide lap, so the lap is the same 1278 m: long for a weapon race, but the brief asked for the whole stadium.
- The BFG's cvars are not in the rule hash (`olyRuleCvars`): a server that changes them changes the BFG race's marks without new record keys. Adding them would rekey every record.

### Needs on Titan

- Play the three under both physics: the steps (does a plasma climb, a rocket and a BFG jump get up each one; any face too high or too low?), the drops, speed round the bends, the ceiling height for BFG jumps.
- Look: the lighting (dark corners between lamps?), the lamp panels, the caution stripes, the walls and floor; the pads both ways.

## O-46 Slide lap: the bends' lane lines broke into dashes — done (needs eyes on Titan)

Seen from above (user screenshot): on the straights the slide lap's yellow lane lines are whole; on the bends they break into short dashes and partly vanish under the floor.

- **Cause.** On the bends (O-44) the lines are nonsolid strips 1 u above the floor, each built with its own corner heights. Where the bank changes from one segment to the next (the 8 eased segments at each end of both bends), a segment's floor is two flat triangles split along the diagonal from its inner start corner to its outer end corner, and the segment's four corners are not coplanar. A narrow strip across that segment, made of its own two triangles, follows a different surface: on the rising half of a bend it lies up to about 17 u under the floor's triangles (`f·(1-u)·ΔB`, ΔB up to about 70 u a segment), on the falling half it floats above them. So the lines showed only where the floor sagged below them: dashes. Rounding each strip corner to whole units put them within a unit of the floor even on the segments with a constant bank.
- **Fix (`venues/slide.py`, `venues/kit.py`).** `MapWriter.slab` (new) writes a thin brush from planes: the strip's outline as vertical sides, any vertical cuts, and a bottom and a top that are exactly the floor's plane (the same three integer points as the floor brush's top face) and that plane lifted `MARK_LIFT` (1 u). `_bend_floor` lays each lane and edge line on the floor's own plane: one slab on a flat segment, two on a twisted one, cut along the floor's diagonal, each on its own triangle's plane. Nothing is under the floor anywhere, and adjacent pieces meet on the floor's creases. The marks' shaders (`oly/slick_lane_mark`, `oly/slick_line_mark`) also get `polygonOffset`, so far off they never flicker into the floor. Still nonsolid, `surfaceparm slick` and the floor and its physics unchanged.
- **Cost:** 1536 → 1920 mark brushes (a twisted segment's strip was two brushes and is two again; the flat segments' strips were one, the eased ones gain the cut). In check.sh on the Mac: bsp 3 s, light 89 s, bspc 59 s (O-44 noted 1 / 31 / 34, R-06 1 / 42 / 48); the light step, which the marks do not touch, doubled too, so the Mac was loaded (another check was running) and the run says little about bspc. bspc builds the bot file from solid brushes only, and the marks are nonsolid.
- **Other markings checked:** the straights' lines, start and finish lines and chevrons are cut flush into the floor by `pave()` (no strips); the slide lap has no chequer strip. The tunnel's start and finish lines (`venues/tunnel.py`) are the same kind of strip, but on its flat floor (not a raised section): whole before and after (they get the `polygonOffset` too).
- **Proof (on the Mac, not the game):** before and after BSPs (`build_stadium.sh`, `BSPC=none OLY_VIS=fast`) drawn by a small z-buffer renderer that reads the BSP's surfaces and colours them by shader (exact float depth, no lightmaps, no polygon offset, so a buried line shows as floor): `build/o46/bsprender.py`, `build/o46/views.sh`, shots in `build/o46/shots/` (not committed), side by side in `cmp-*.png`. Top view of the east bend's ease: before, dashes; after, four continuous lines. From a player's eye entering the east bend and from high over it: before, scattered yellow flecks; after, whole lines following the bank. The tunnel's start lines and the west bend's join: whole in both.
- **Needs on Titan:** look at both bends from the track and from above (the stands' roof edge), under preset-competitive and preset-ultra: whole lines, no flicker.

## R-05 Players kicked with "Flooding the server" — done

Seen on Titan: a player dropped with "Flooding the server" as the Sprint final went live, and on joining during heats. Three causes, fixed in depth:

- **Game: two spawns in one server frame.** Each `ClientSpawn` flips `EF_TELEPORT_BIT` and steps `PERS_SPAWN_COUNT`. `OLY_StartActive` respawned everyone (`OLY_RespawnPlayers`) and then `OLY_StartHeat` spawned them again; a join during heats or an elimination ran `RACE_ClientBegin`'s spawn and then `OLY_ClientBegin`'s spectator spawn. The two flips cancelled and the count rose by 2. Now heats leave the spawn to `OLY_StartHeat`, and `ClientBegin` asks `OLY_JoinsToWatch` first so the one race spawn is already the spectator spawn. `ClientSpawn` itself keeps the first spawn's bit and count step for a later spawn in the same frame (admin commands batched together still do that), and logs `ClientSpawn: N again in the same frame (R-05)`.
- **cgame: a respawn loop.** With no teleport, prediction used `nextSnap` (the new count), `CG_Respawn` set `thisFrameTeleport`, the next frame predicted from `snap` (the old count), and each swap ran `CG_Respawn` again, sending `raceinit` and `specresp`: a dozen commands per snapshot at `com_maxfps 1000`. `CG_NewSpawnCount` (`code/cgame/cg_respawn.h`) acts on a count once, and ignores prediction falling back to the older snapshot.
- **Engine: the flood score only counted same-frame bursts.** `floodScore` was an int, so `(int)(score + 1 - msec / 1000)` stood still for commands 1–999 ms apart. It is a float now (`SV_FloodScore`, `code/server/sv_flood.h`): a burst of about `sv_floodProtect` commands, decaying at 1 a second. The cgame's own polls (`score`, `acc`) are about one a second and never together, so they stay under it.

Checks: `tests/flood_respawn_regression.c` (run by `check.sh`) models the prediction swap and the flood math; `smoke.sh` (SMOKE_BOT) runs a sprint whose heats go live by the clock, adds a bot during the heats, and fails on any `again in the same frame` line, and on "Flooding the server" anywhere.

## S-01 Sync with upstream Splicho/openql 2.3.0 — done (needs a manual pass and Titan)

Upstream 2.3.0 (`c84d5782`) is merged into fork-build: PlusPlus (Settings → ++, every `pp_*` off by default), Freeze Tag fixes and the watermark removal. See `docs/upstream-sync-2.3.0.md` §8. For Olympics, two ++ caches stay off while `cgs.olympics` is set: `pp_predict`, because events switch physics, and `pp_hudCache`, because its key holds no Olympics state. If a later Olympics change adds client-side physics that does not travel through `CS_PMOVEINFO` or the player state, keep it out of any cache. Still open: the §8 manual pass and a Titan build with `contrib/plusplus/test-linux.sh`.

## O-47 Admin players run `oly_event` and `oly_next` from their console — done

On the LAN server nobody has rcon, and `oly_event` / `oly_next` were server console commands only, so a player typing `oly_event slidelap` got the help line. Now an admin player runs them from the in-game console.

- **Who is an admin:** the same test as `oly_place` (`OLY_IsAdmin`): the listen server's own player (`localClient`), or privileges ≥ 2 (an admin in `access.txt`, or `addadmin`). New: `oly_login <password>`, with the server cvar `oly_adminPassword` set (empty by default: no login), gives the player privileges 2 for the session (as `addadmin`, but nothing is written to `access.txt`; gone when they leave). A wrong password holds the next try for 2 s. Chosen over a list of `cl_guid` values: a guid is per install and players would have to find and send theirs; a password in `server.cfg` is one line.
- **One path:** `OLY_AdminCommand` runs both commands for the server console (client -1) and an admin's client: the same checks (intermission, pause), the same change, the reply to whoever asked. `oly_event` without a name lists the map's events (`OLY_EventList`).
- **Log:** `OlyAdmin: <client> "<name>": oly_event <name>` for what an admin ran, `... refused: oly_event <name>, not an admin` and `... refused: wrong oly_login password`, `... logged in with oly_login`.
- **Client:** on an Olympics server the cgame registers the `oly_*` commands (`CG_InitOlympicsCommands`), so they tab-complete; the engine completes the event of `oly_event`, `oly_top`, `oly_pb` and `oly_rules` from `CS_OLY_EVENTS` (717, the map's events, space separated, checked by the game once a second), in `CL_CompleteOlyEvent`. A stock client ignores the configstring and still sends the commands.
- **Help:** `oly_help` (any unknown `oly_*` too) lists the commands, the admin ones and `oly_login`.
- **Test:** `smoke.sh` (SMOKE_BOT) adds a bot and drives it with the new console command `oly_botcmd <client> <command...>` (`trap_EA_Command`, the path a player's command takes): its `oly_event longjump` is refused and changes nothing, a wrong `oly_login` is refused, the right one logs it in, and its `oly_event longjump` starts the long jump's intro.
- **Needs on Titan:** a real client on the LAN: `oly_login`, then `oly_event <TAB>`.

## O-48 Olympics announcer: spoken phrases for the round — done (needs ears on Titan)

The server announces the round with prerecorded phrases (Steam voice is relay only, so no live voice). README §2 "Locutor" has the full table.

- **Protocol:** `olyann <phrase> [<phrase>...]` (`OLY_Announce`, `g_gametype_olympics.c`), to everyone or to one client; never to bots. A phrase is a clip name, `[a-z0-9_]`: no shared enum to keep in step, and a new phrase is a new clip. What goes to everyone is logged as `Olympics: announce <phrases>`. An event's title is `ev_<name>`; a combined event's first intro says its name and its first leg's.
- **Phrases (25 + 43 event titles):** `next_event`, `practice`, `three`, `two`, `one`, `go`, `get_ready`, `next_heat`, `final_heat`, `last_standing`, `thirty_seconds`, `ten_seconds`, `time_up`, `platform_shrinks`, `new_pb` (the player), `new_record` (everyone), `foul` (the player), `eliminated` (the player), `results`, `final_results`, `no_marks`, `gold_medal`, `silver_medal`, `bronze_medal`, `you_win` (each to its player). A heat has only 3 s to GO, so it gets one word ("get ready", "next heat", "final heat") and GO, not 3-2-1. No "last lap": the laps are one lap.
- **cgame** (`cg_olympics.h`, pure and tested by `tests/olympics_hud_regression.c`; `cg_servercmds.c`): a queue of 8, one phrase at a time on `CHAN_ANNOUNCER` at `s_announcerVolume`; the next starts when the clip's length (read from its WAV header) plus 120 ms has passed. A phrase already waiting, or taken in within 2.5 s, is dropped; one that waited over 4 s is dropped; `three`/`two`/`one`/`go` clear the queue first. Cvars `cg_olyAnnouncer` (default 1) and `cg_olyAnnouncerLang` (default `en`; its leading letters, anything odd is `en`). Clip lookup: `sound/oly/announcer/<lang>/<phrase>.wav`, else `en`, else silence; cached per phrase until the language changes.
- **No old sound replaced:** Olympics had no countdown beeps (only centre prints), so with the announcer off it is as before.
- **Clips:** `misc/olympics/announcer/gen_announcer.py` (macOS `say` at 190 wpm, Daniel en-GB and Mónica es-ES, `afconvert` to 22050 Hz mono 16 bit, quiet ends trimmed, a plain 44 byte header). The clips are committed (Linux has no `say`); `build_stadium.sh` packs them into `oly_stadium.pk3`. English titles that read badly aloud have spoken forms ("One hundred metre hurdles", "B F G tunnel race"); Spanish has every title.
- **Checks:** `check.sh` runs `gen_announcer.py --check` (every phrase the game sends and every event has an English clip, and every phrase has a text) and checks the pk3 has the clips; `smoke.sh` checks each whole round announces its intro (`next_event ev_<event>`), practice, start and results, and that no announcement has a bad phrase.

### Needs on Titan

- Listen to both languages in a real round: the voices, the volume against the game, whether the queue's pace feels right (the intro's two phrases, the medal after "results"), and whether "foul" is too chatty in practice.


## O-49 Moving targets take a new path each round — done

The user: the lightning tracking target (`lgtrack`) moves the same way every time, round after round and for every player, so it can be learnt. Wanted: within a round everyone gets exactly the same path (fair), but every round a different one, of the same difficulty.

- **Cause:** the station file (`range.py`) gives each moving target one fixed path (`path`, `speed`), and the round's copy of the station (`oly.station`) used it as it was. The same held for `rocketmove` and `flyingtarget` (same path machinery) and `skeet` (20 fixed throws in a fixed order). `flickrail` had the opposite problem: its draw used `random()` per player, so players of one round got different sequences.
- **The round's seed:** `OLY_RoundTargets` (`g_gametype_olympics.c`) draws `oly.targetSeed` from `trap_Milliseconds`, `trap_RealTime`, `level.time`, the last seed and a counter; once at the intro (intro and practice) and again at GO (the competition, every heat of it), so practising never shows the competition's path. It reshapes `oly.station.targets` from the station's own (`oly.baseTargets`) and logs `Olympics: targets <event> practice|competition seed <hex>`. Every combined event leg is a round of its own. `oly_targetSeed` (default 0) fixes the seed for every round (practice gets one derived from it), for replays and tests.
- **Reshaping (`OLY_TargetsVary`, pure, in `g_olympics_marks.h`):** a path's corners (origin and path) are put in a new order, maybe mirrored across the station's yaw, each moved up to 25 % of the box they span, all clamped to that box (so the path stays where the station's did, in front of the bay wall, over the field, in the sky). A draw is kept only when it is as hard: lap length within 3 % at the same speed, total turning within 20 %, no leg shorter than 40 % of the mean leg (`OLY_PathFair`); up to 2000 draws (2–13 % pass, so it never runs out in practice), else the station's path turned round or mirrored (exactly as hard). Skeet: the 20 throws are dealt anew to the 20 slots (each slot keeps its time), and to the two houses afresh, 10 each, a throw from the other house being its mirror image (only when the station has a launcher there). Flick rail: its draw comes from the round's seed and the target's number, so it is the same sequence for everyone in the round. `runrail` and `raildist` targets stand still and are left as they are.
- **Same for everyone:** the seed is the round's, and targets move on the server (`OLY_TargetMove` sends a fresh `TR_LINEAR` each frame), so the owner, spectators following them and the solo view see the same thing; the cgame needs nothing new. Bots aim at the target entity, so they play any path.
- **Marks and records:** the scoring is unchanged and the record key is still the station's own hash (`OLY_BuildKey` with the station file's targets), so no `.version` bump: marks stay comparable.
- **Checks:** `tests/olympics_records_regression.c` reshapes the stadium's three paths with 100 seeds each (100 different paths, none the station's; the same seed twice gives byte-identical targets and positions; length, turning, shortest leg, speed in band; every corner inside the box) and skeet's throws (the same throws, each at its slot's time, 10 per house, launched outwards); seed 0 and standing targets are left alone. `smoke.sh` checks every round with targets logs a seed, no two rounds share one, and in the bot step practice and competition differ.

## O-50 Safe chat commands: `!h`, votes, stats — done

The user: the welcome must say `!h` shows the help; players vote events, list them and see records, medals and their stats from chat; all of it filtered and capped so only static commands and values get through, names are never an input, and nothing a player types can harm the server or the scores.

- **Parser (`g_olympics_chatparse.[ch]`, pure, links alone):** a command is `!` + 1..8 ASCII letters matched exactly (lowercased) against a static table (`h help events rules vote yes no veto top pb records medals stats`); anything else is ordinary chat, untouched. Once the command matched, the rest may only be ASCII letters, digits and spaces, the line at most 48 characters, at most one argument, of the command's kind: an event name equal to one in the event table (lowercased; table names that are not `[a-z0-9]{1,24}` never match), `next` (only `!vote`), or a page 1..20 (digits only, no leading zero). Anything else (colour codes, quotes, `;`, `%`, `\`, control characters, bytes over 127, long lines, names) is refused whole. The result holds only table values: a command id, an index into the event table, a page.
- **Glue (`g_olympics_chat.c`):** `Cmd_Say_f` (say and say_team) hands the concatenated line to `OLY_ChatCommand` before anything else; a recognised command is swallowed (no `say:` line, no chat), a refused one gets a fixed usage reply. Replies and logs print only the table's names (`OLYC_CmdName`, `ev->name`, `ev->title`); no chat text reaches a format string, a log line, `trap_SendConsoleCommand` or the command buffer (check.sh greps the chat files for those calls). Every reply is one `print` to the asking client, cut at 900 characters (no quotes or backslashes, UTF-8 kept whole), lists paged 8 lines a page; a player name in a reply (records, the vote's caller) is cut to 20 visible characters and stripped of quotes, `\`, `%`, `;` and control characters.
- **Rate:** a token bucket per client on `level.time`: 3 at once, then one every 2 s. A command over the rate is swallowed; "slow down" (and its log line) at most once per 2 s. So a client spamming commands costs at most one reliable command per allowed command, under `sv_floodProtect` (R-05) and the engine's 64 reliable command slots.
- **Votes:** `!vote <event>` / `!vote next`, `!yes`, `!no`; one at a time, open 20 s. Voters: every connected human, playing or spectating (they play the next round); bots neither vote nor count (`oly_voteBots 1`, a temp cvar, lets them, for the smoke test). The caller votes yes; it passes as soon as yes is over half the voters, fails as soon as no is half or more, or at the 20 s. 30 s between votes, 60 s between one player's calls, none in the intermission (an open vote is dropped there). It may only pick a round's event (`OLY_VoteApply`): in an intro or a practice (no mark counts yet), not a combined event's leg, not paused, the event starts now (`olyForcedEvent` + `OLY_StartIntro`, as `oly_event` without ending a round); else it waits as `olyVotedEvent` for the next intro that is not a combined event's next leg (an admin's `oly_event` goes first, the voted event after). `!vote next` only in intro/practice (else refused at the call, and void if the competition started meanwhile). Refused: the event cannot be played on this map, is not in `oly_voteEvents` (default `all`), is the one being played, or is already queued. `oly_allowVote 0` turns votes off. Admins (`OLY_IsAdmin`) `!veto` the open vote and the queued event. Announcements go to each client through `OLY_ChatLines` (no broadcasts). Log: `OlyVote: <client> called <event> (now|next round)`, `OlyVote: <client> votes yes|no`, `OlyVote: passed <event> now|next round (...)`, `OlyVote: failed <event> (majority against|time up, ...)`, `OlyVote: vetoed by <client>`, `OlyVote: playing <event>`.
- **Information:** `!events` (this map's events, wrapped, paged), `!rules [event]`, `!top [event]` (top 10 verified, best 3 of the other pools when they have marks), `!records` (each event's server record on this map), `!pb [event|page]` (own bests on this map's keys), `!medals` (new: the server's medal table, top 10 by gold, silver, bronze, per pool, built from the player files at map start and updated by `OLYR_RoundResult`; `OLYR_MedalTable`), `!stats` (new `OLYR_Stats`: medals, saved marks, their attempts, and records held on this map). Medals were already stored per player (`medals` in the player file); nothing new is written.
- **Welcome:** the join line ends with "Say !h in chat for help".
- **Tests:** `tests/olympics_chat_regression.c` (check.sh, with and without `NDEBUG`): known commands with case variations and spaces; lines that must stay chat; ~60 lines that must be refused (`%s %n`, `^1`, `;`, quotes, `\`, newlines, tabs, UTF-8, `\xff`, huge and negative and zero-padded numbers, a player's name, unknown events, invalid names in the table, extra arguments, over-long lines); and a 300000-line fuzz from command prefixes and hostile pieces asserting every result holds only table values (valid command, event index of a valid name that is the line's argument, page 1..20, OK lines only `[A-Za-z0-9 ]`). The records regression checks the medal table (order, ties, cap of 10, a player entering from outside, rebuilt from files) and `OLYR_Stats`. `smoke.sh` (SMOKE_BOT): a bot (`oly_botcmd <n> say ...`) calls no vote while `oly_voteBots` is 0; three malformed `!vote` lines (`strafe;oly_event rjhigh`, `%s%n%n`, `^1strafe`) are refused and change nothing; a fourth command at once is refused as too fast; `!foo bar` goes on as chat; no command reaches the chat; then `!VOTE Strafe` passes alone and starts the strafe intro.
- **Needs on Titan:** real clients: `!h` readability in the console/notify lines, a vote with two people, and whether 3-then-1-per-2-s feels right.


## O-52 Ghost replays: the record's run (or a bot's) plays in practice — done (needs eyes on Titan)

The user: during an event's practice, show a demonstration run looping, a bot's or the record holder's, without a real client playing it. A client demo cannot play inside a server, so the server records runs and plays them back. README §2 "Fantasma" has the player's view.

- **Recording (`g_olympics_ghost.c`):** every server frame, for each client in an attempt (`oc->state != ATT_IDLE`) of an event with records (no elimination, team or combined event as such), a sample every 50 ms: origin, view angles, legs and torso animation, weapon, movement direction, `EF_FIRING`, and the jump, shot and jump pad events from `ps.events`. While the player stands still armed at the start only the last 0.5 s is kept (armed lasts the whole run-up in the long jump). Bots record in practice and competition, players in competition only. 16 runs record at once (a pool of buffers); over 2 minutes a run is dropped. `OLY_RecordMark` calls `OLYG_Mark` with the mark (and the pool, when the mark is a new server record), which adds the final sample and keeps the run: a new record's (a verified record's run is never replaced by an unverified one), or a bot's that beats the bot demo of that key. Nothing flows back: records never read a ghost.
- **File (`g_olympics_ghostfile.c`, `g_olympics_ghost.h`):** `olympics/ghosts/<event>-<FNV-64 of the key>.ghost` and `...-bot.ghost`, the key being the records' (`event@map~station#r<v>-<physics>-<hash>`), stored whole in the file and checked on load. The name is made from the key alone (letters and digits of the event, a hash), so nothing a player types reaches a path, and it stays under `MAX_QPATH`. Binary, little endian: magic `OQLG`, version 1, kind, flags (verified), sample time, count, mark, data length, FNV-1a checksum, key, name, date, then the samples: a flags byte, the origin as an i16 change in 1/8 units (i32 absolute on the first sample and across teleports), and only the fields that changed. About 7 KB for 30 s; the worst case of the longest run (2401 samples, everything changing, two events each) is 62.5 KB, under the 64 KB cap. The decoder takes untrusted bytes: every read is bounds checked; magic, version, kind, flags, sample time, count, length, checksum, text (printable ASCII, bounded), key, world bounds, animation, weapon, event (a whitelist) and the exact end are all checked, and a file is taken whole or refused (`olympics: ghost <path> refused: <why>`).
- **Playback:** with `oly_ghost` 1 (default) in the intro and practice, 2 also in the competition (a pacer), 0 never; never on the podium. One entity, `ET_PLAYER` with no client behind it (number ≥ 64), `PW_INVIS` (the see-through shell any client draws), `contents` 0, `clipmask` 0, `solid` 0, no damage: gates, targets, finishes and scores look at clients, so it touches nothing and nobody touches it. Its `clientNum` borrows a connected client's model (the ghost's own player if here, else a bot, a spectator, anyone); with nobody connected there is no ghost. The server interpolates between samples every frame (`TR_INTERPOLATE`, as players), sends the samples' events with `G_AddEvent`, flips `EF_TELEPORT_BIT` across a teleport and at the loop's restart, and holds the last pose 1.5 s. A new run saved during the round plays from the next loop. The solo view (O-39) leaves it visible to everyone: it is a demonstration, not a rival. Missiles and rail trails are not replayed (the muzzle flash and the LG beam are).
- **Label:** `CS_OLY_GHOST` (718), `"<entity> <label>"`: "Record: Name 7.42 m", "Record (unverified): ...", "Demo: 5.80 m (Sarge)". The OpenQL cgame draws it over the ghost (`CG_DrawOlympicsGhostLabel`); a stock client ignores it. A chat line says the same when the ghost appears in a round.
- **Commands:** `oly_ghost_clear <event>` (server console, or an admin player as in O-47): the event must be in the tables; it empties every `olympics/ghosts/<event>-*.ghost` (no remove syscall: an empty file is no ghost). `oly_ghost_status` prints where the ghost is and what it shows.
- **Checks:** `tests/olympics_ghost_regression.c` (in `check.sh`): round trips (30 s run, 2 samples, the worst case at the cap), runs the encoder refuses, a too small buffer never written past, every truncation and every byte flipped three ways refused, 200 000 random changes with the checksum made good and 20 000 garbage buffers (each either refused, or a ghost with every value in range), paths (no key can steer them). Built with ASan and UBSan here too: clean. `smoke.sh` (SMOKE_BOT): after the bots' long jumps a demo ghost is saved and its file exists (≤ 64 KB); in the next long jump practice a ghost entity (number ≥ 64) appears and moves; at GO with `oly_ghost` 1 it goes, with 2 it comes back as a pacer, and `oly_ghost_clear longjump` clears the files.

### Needs on Titan

- Watch a ghost in a practice: the see-through look, the label, the animation (legs while running and in the air), the loop's restart. Try `oly_ghost 2` in a race against the record's ghost.

## O-51 Bots for every event — done

Bots must be able to play every event as it is meant to be played and reach a decent mark (not world class). Bots still never set records, PBs or medals (`OLY_ClientStore` returns -1 for them).

- **Lacked a pilot (14):** `strafe`, `rjhigh`, `strafejump` (jump.c); `platforms`, `obstacles`, `icecircuit` (course.c); `icefall` (arena.c); `rocketmove` (aim.c); `rjdouble`, `pcheight`, `pctime`, `gjlong`, `gjplatform`, `rpcombo` (weapon.c). The pentathlon has none of its own (its legs do).
- **Shared parts (pure, `g_olympics_marks.h`, tested in `TestBotPilotsO51`):** `OLY_BotStrafeAngle` (PM_Accelerate's best angle: cos θ = (W − aWdt)/v), `OLY_BotStrafeView`, `OLY_BotStrafeHop` (one command of a strafe-jump run toward a yaw: jump on the ground; in the air forward and a side key at the strafe angle off the velocity, on the side of the way it wants, alternating when on it; past a cap it only turns), `OLY_BotBounceZ` (a grenade's height, bouncing at 0.65), `OLY_BotJumpLead` (how long before a grenade goes off a jump must start to be some height up), `OLY_BotSlickSteer` (on ice: wish along the difference between the velocity it has and the one it wants, only as much as needed).
- **The pilots:**
  - `strafe`: stands still to arm, picks the way with the most flat room (16 directions), strafe hops along it; a wall within its speed + 128 turns it 60°.
  - `strafejump`: from the flag, strafe hops toward a point 512 ahead on the lane's middle line.
  - `rjhigh`: under 1024 u of open sky, standing, jumps and fires straight down (pitch 89).
  - `platforms`: on the ledge (or slow) runs at the next platform and jumps at the edge (a floor probe); landing fast on a platform, jumps again at once. In the air it predicts where it comes down (`OLY_LandingPoint`): short of the platform it strafes for speed, long it brakes (back key along its velocity), close enough it lets go; side keys keep it on the middle.
  - `obstacles`: as the time trial, then along the lane's middle (the beam is there). Jumps at a step face (a box over the feet from step height to 44 u hits it within 96 u) and where the middle line's floor ends; crouches when a box 44–56 u over the feet hits a roof within 48 u, or when it could not stand up where it is (the tunnel). A fall puts it on a checkpoint and it runs on.
  - `icecircuit`: from the mat like the time trial, then `OLY_BotSlickSteer` toward the next gate (then the finish) at up to 300 u/s (200 close to it); off the mat and not timed it brakes to a stand, then back to the start.
  - `icefall`: `OLY_BotSlickSteer` to keep to the middle (the rings sink from the outside), and toward the nearest opponent within 224 u that is no nearer the middle than itself (32 u slack), facing it, gauntlet on within 64 u. Forward and side keys carry the wish while it faces the opponent.
  - `rocketmove`: the flying target's rocket pilot (`AIM_BotRockets`), which leads the target.
  - `rjdouble`: steps to 40 u from the wall, jumps and fires straight down; near the top of that jump (going up under 150 u/s), the second rocket at the wall 48 u under its feet.
  - `pcheight`, `pctime`: stopped at the wall's foot, then a plasma climb (pitch 70, forward, jump); over the top, forward onto it.
  - `gjlong`: a grenade straight down 160 u behind the line, then 224 u back, and a run timed so it is 16 u past the grenade as it goes off (it predicts where: `BG_EvaluateTrajectory` and the bounces); jumps with the lead that puts it 32 u over it.
  - `gjplatform`: a grenade at the next face's foot, standing where it will go off, a jump with the lead, forward in the air.
  - `rpcombo`: the tunnel bot's start; one rocket jump over the striped strip, then at the wall a jump and a rocket down, the plasma gun, and a climb.
- **Check:** the game's table check (`OLY_CheckEvents`) says `bad event <name>: no bot pilot` for an event without one (combined events excepted), and `smoke.sh` fails on it. The bot step (`SMOKE_BOT`) now plays every event: the jump ones and the weapon ones in the results loop (each bot's best in `bot_bounds`), `obstacles` and `icecircuit` with the courses, `rocketmove` with the aim events, `icefall` in a step of its own (ended after 20 s if nobody fell in), with CPM and with VQ3. The pctime "no pilot" step is gone. The Steam run keeps the old set (its configs are what it tests). A bot smoke now takes about 12–13 minutes (CPM 732 s, VQ3 803 s, both at once on the Mac; the whole `check.sh` passed inside `timeout 2400`), so the engine's cap is 1500 s and `check.sh` runs the CPM and VQ3 smokes alongside each other.
- **VQ3:** `pctime` is CPM only (not played on VQ3). `rpcombo`'s 20 m wall is out of the bot's reach: the rocket at the wall's foot gives about 540 u/s up, but the launcher's refire (and the 200 ms drop and raise) keeps the plasma gun back until about the top of that jump, and from there a VQ3 plasma climb (716 u/s² against gravity 800) only slows the fall. A plasma climb first and a rocket later falls short too. The earlier estimate (O-35, "look possible") holds only for a human who switches sooner, if at all; the smoke does not test `rpcombo` under VQ3.
- **CPM `pcheight`:** the bot climbs past the 64 m wall top within the 5 s window (74 m): the event's height has no cap in CPM.

### Bot marks (two bots, skill 1)

| Event | VQ3 | CPM |
|---|---|---|
| `strafe` | 29.5 m/s (23.4–24.1 m/s with O-53's 8 ms steps) | 28.2–29.8 m/s (25.0–25.8 m/s with O-53) |
| `strafejump` | 32.5 m/s (24.6 m/s with O-53) | 32.5 m/s (24.7 m/s with O-53) |
| `rjhigh` | 8.6 m | 9.6 m |
| `platforms` | 100 platforms in a whole round (all 10 levels; the smoke stops at the first landings) | 100 platforms |
| `obstacles` | 17.2–17.3 s | 16.9–17.0 s |
| `icecircuit` | 26.1–26.2 s | 26.1 s |
| `icefall` | one pushed in after 3.2–14.3 s (once both lasted the 90 s) | one pushed in after 2.3–12.8 s |
| `rocketmove` | 60–70 points (first mark 60) | 80 points (first mark 50) |
| `rjdouble` | 11.1–11.5 m | 13.2–13.7 m |
| `pcheight` | 11.2 m | 74.4 m |
| `pctime` | not played (CPM only) | 3.8 s |
| `gjlong` | 19.4 m | 25.0 m |
| `gjplatform` | 8.9 s | 8.7 s |
| `rpcombo` | out of reach | 7.9 s |

## O-53 Fair, reviewable marks: fixed-step physics, flags, review, run logs — done

The user: marks must be fair (the same for every frame rate) and reviewable. **Rule: never auto-ban or auto-reject a mark** — players are creative and valid physics exploits count; odd marks are flagged for a human.

- **Physics depended on the frame rate (verified).** Olympics never set fixed steps: `ClientThink_real` ran `Pmove` with each command's spacing (split only above 66 ms), so 60/125/250/333 fps moved in 16-17/8/4/3 ms slices. A command covering several slices also moved differently from the same command sent at every slice (`Pmove` turned a held jump into `upmove 20` after the first slice, and `PM_CmdScale` counts `upmove`; `PmoveSingle` edits its copy of the command). Measured with `tests/olympics_fixedstep_regression.c` (the game's `bg_pmove` on a flat floor, the same input at each rate through the server's path): before, the long jump went 213.44 u at 60 fps and 215.04 at 125-333; the strafe-jump top speed spread 0.83 % in VQ3 (373.4-376.5 u/s) and 0.30 % in CPM, and differed between 125, 250 and 333 too.
- **Fix:** `pmove_fixed` / `pmove_msec` (new game cvars, default 0 / 8; `bg_pmove.c` `PM_SetFixedMsec`, `PM_FixedTime`). With them, a command's time is rounded up to the 8 ms grid (`ClientThink_real` and `Pmove` alike), the player moves in slices of exactly 8 ms, each with the command as sent, and a command that ends on the grid point already reached moves nothing. Both Olympics presets set `pmove_fixed 1`, `pmove_msec 8` (restored at map end like every preset cvar). The values reach the cgame in `CS_PMOVEINFO`, so prediction steps identically; the view is drawn at the current time along the move (up to 8 ms back from the grid point), so it glides at any frame rate. After: the jump, the long jump and the strafe follow the same path (every 200 ms, bit for bit) at all rates, and the marks are identical at 125, 250 and 333 fps; at 60 fps a mark measured after each 16-17 ms command differs by ≤ 0.02 % (the server measures after each command), and the strafe differs only because a 60 fps client sends one view angle per two slices (input resolution, not physics). Bots used to move in the server frame's 25 ms slices; in 8 ms slices, like a 125 fps player, the weapon-boosted tunnel races are slower (`SnapVector` truncates the velocity after every slice): plasma 85-96 → 112-116 s VQ3 and 49-52 → 52-55 s CPM, rocket 56 → 59 s VQ3 and 41 → 47-48 s CPM, BFG 50 → 54-62 s VQ3 and 44 → 44-50 s CPM (smoke.sh's bands updated); the running, bhop and slide events did not move. A client built before O-53 still plays: its prediction steps differently and gets small corrections.
- **Keys:** `pmove_fixed` and `pmove_msec` joined `olyRuleCvars`, so every key's rules hash changed. Per the user (development), no migration or separation logic: old marks stay in the files under their old keys and match no board. SERVER.md §5 says the records can be wiped at this update; the game never deletes record files.
- **Steam pools (verified):** `oly_requireSteamAuth` defaults to 1, the Titan cfg sets 0 (now commented: LAN/test only). Pools stay separate; boards label unverified and guid marks; a new mark in the unverified pool that does not beat the verified record is announced as the best unverified, not as a server record. SERVER.md §5: public servers must use 1.
- **Lag bursts (verified):** a command's time is clamped to +200/-1000 ms of the server's clock, and nothing looked at timing. Now each attempt counts timing anomalies: a gap over 250 ms between commands, over 250 ms of command time moved in one server frame (a burst after lag or loss), a clamped time.
- **Flags, not rejections (`g_olympics_fair.h`, `g_olympics_fair.c`):** every saved mark gets `flags` (in the player file as names): `unverified`, `guid` (who made it, not a review), `speed_over_band`, `height_over_band`, `score_over_band`, `time_below_floor`, `teleport_jump`, `lag_burst`, `cheats_cvar` (noclip/god/notarget, timescale), `resim_mismatch`, `test`. Thresholds are data: `olyFairRules[]`, one row per event (VQ3 and CPM speed bands, rise, score band, time floor) and `"*"`; a timed event's floor is also its station's straight length at the band's speed. Bands sit well above the bots' marks (smoke.sh's `bot_bounds`) and the simulation. A flagged mark is saved and ranked like any other; `oly_top`, the TAB board (`OLY_BOARD_REVIEW`) and the intro banner show "(under review)", and a record says "New server record (pending review)!".
- **Review (`oly_review`, admins and the server console):** `list [event] [pool]`, `ok <event> <rank> [pool]` (clears the review flags), `reject <event> <rank> [pool]` (the mark moves to the player file's `rejected` list and leaves the board; never deleted), `rejected [event] [pool]`, `restore <event> <n> [pool]`. Arguments are whitelisted (`OLYRV_Parse`: an event name from the tables, rank 1-10 or n 1-32, a pool word, nothing else); every action and refusal is logged `OlyReview: …`. Records API: `OLYR_SubmitFlagged`, `OLYR_AddFlags`, `OLYR_ReviewOk`, `OLYR_Reject`, `OLYR_ListRejected`, `OLYR_Restore`.
- **Run logs (`g_olympics_runlog.c`, format in `g_olympics_fair.h`):** from the last command before an attempt runs, every command the server moves the player with (serverTime, angles, buttons, moves, weapon; delta coded, ~4-8 bytes each), what the server changed between moves (`SYNC`: pushes, teleports, freezes, respawns), and checkpoints (origin, velocity) every 16 commands. For a new PB in the board's top 10, or flagged: `olympics/runs/<pool>/<key>/<id>.run`, versioned, CRC-32 checked, ≤ 64 KB (about 60 s at 125 commands/s; longer runs keep their beginning, marked truncated), read with every length bounded. Separate from O-52's ghosts.
- **Re-simulation:** for the pure movement events (`resim` in `olyFairRules`), the server replays the saved log through `Pmove` on the same map (`trap_Trace`, other players out of the way), applying the syncs, a few hundred commands a frame in `OLY_RunFrame`, and compares each checkpoint (0.5 u / 0.5 u/s); a mismatch adds `resim_mismatch` (never removes the mark). Skipped, never flagged, when the rules or the fixed step changed before it ran.
- **Test-only cvars:** `oly_testMarks 1` saves bots' marks (guid pool, cheats or not); `oly_testFlag <name>` puts a flag on every mark saved. `oly_runLogs 0` turns logs and replays off.
- **Checks:** `tests/olympics_fixedstep_regression.c` (before/after table above; asserts the frame rate changed marks before and the paths and marks are identical after), `tests/olympics_fair_regression.c` (run log round trip, the 64 KB cap, 20000 fuzzed and 5000 garbage files under ASan/UBSan, thresholds, key directories, the review whitelist), `tests/olympics_records_regression.c` `TestReview` (flags in files and boards, ok/reject/rejected/restore), all in `check.sh`. `smoke.sh` (bot step): with `oly_testMarks` a bot's long jump is saved with no flags, its run log is written and the replay says `resim ok`; with `oly_testFlag test` a sprint mark is saved flagged and the board shows the record under review; `oly_review` list, ok, reject, rejected, restore from the console, and bad arguments refused; no `resim mismatch` at all. In the smoke the bots' long jumps (21-23 commands, about 810 bytes) and sprints (409 commands, 2684 bytes, 26 checkpoints) replayed with `resim ok`, off by 0.000 at most.
- **O-51 bot bands after the 8 ms steps (O-53b):** the merged tree failed `check.sh`: `SMOKE FAIL: the bots' strafejump marks are out of 25000-40000: Sarge 24656 Grunt 24656`. Every bot mark was measured in one CPM and one VQ3 smoke run (with each mark logged instead of failing on the first one). Only the two air-strafe events moved: `strafejump` 32.5 → 24.7 m/s CPM, 32.5 → 24.6 m/s VQ3; `strafe` 28.2-29.8 → 25.0-25.8 m/s CPM, 29.5 → 23.4-24.1 m/s VQ3 (still in its band, but 6 % above the floor). Everything else stayed in band and close to the O-51 table (`rjtunnel` VQ3 18.2 → 17.5 m/s, CPM 26.1 → 24.9). The pilot is not the cause: a flat-floor run of `OLY_BotStrafeHop` on the game's `bg_pmove` (one 25 ms command per server frame, 124 m from standing) reaches 1042 u/s VQ3, 1047 CPM in 25 ms slices and 792 / 804 u/s in 8 ms slices, as the smoke measures. Every variant tried did worse or gained at most 2 % in one preset and lost in the other: the angle for one 8 ms slice (542 / 550: the command keeps its view for 3-4 slices while the velocity turns), the angle scaled 0.9-1.6, other side alternations, jump held into the landing. So the pilots stay as they are, with a comment in `OLY_BotStrafeKeys` on why. `smoke.sh` bands: `strafejump` 25000-40000 → 20000-30000, `strafe` 22000-37000 → 19000-30000. A pilot that stops air-strafing (about 11 m/s) still fails both.

### Needs on Titan

- Wipe (after backing up) `server-home/baseq3/olympics/` records as SERVER.md §5 says.
- Feel the prediction at 125 and at 240+ fps: the view should glide, with no jitter from the 8 ms steps.
- Watch `OlyReview:` lines over real rounds and tune `olyFairRules` if good runs get flagged.

## O-54 Trampoline target: one painted image, not 161 ring prisms — done (needs eyes on Titan)

Seen on Titan (high preset, user screenshots): the trampoline target's rings showed dark shadows and smears that came and went as the camera moved, as if the rings and the paved square fought.

- **Cause.** `jumps.py _target()` built the rings as 161 brushes 1 u proud of the paved square (a 16-gon middle and 9 rings of 16 quads), every vertex rounded to whole units by `prism()`: thin slivers, 1 u lightmapped sides that cast and catch shadow, many coplanar neighbouring tops, and the square's own top 1 u under all of them.
- **Fix.** The square is one brush again, its top a new shader `oly/tr_target` (`lit_shader`, lightmap times image, nopicmip) over a generated image (`textures.bullseye`, `IMAGES["tr_target"]`): 1024² over the 24 m square (0.75 u a texel, 42.7 texels a ring), yellow middle (pad_yellow's colour), then the track's red and the lines' white in turn, 10 rings of 1 m, anti-aliased edges, the average of `base_floor/concrete` (78 73 66) outside, a faint mottle, no per-pixel noise (that made 900 KB in the pk3; now about 300 KB). `kit.fitted()` writes the face's texture shift and scale so the image lies once over the square, centred on `TR_TARGET`; `_brush()` takes such a texture besides a plain name. Nothing lies over the floor any more, so nothing to fight; landing on the target is now at floor height, 1 u lower than on the old rings (the scoring's 2 u height check and the 1 m rings by distance from the mark, `OLY_TrampolinePoints`, are unchanged).
- **q3map2 and our images.** q3map2 finds none of the `oly/*` images (bsp.log: "Couldn't find image for shader textures/oly/..."; the build gives it `fs/baseq3/scripts` only), so it takes each to be 64×64 and writes texture coordinates in that unit. `fitted()` counts on that (`kit.Q3MAP2_IMAGE_PX`), and `build_stadium.sh` stops if q3map2 ever finds `tr_target`'s image. The same applies to every other oly image: tiled at 0.5 u a texel of a 64 texel image, a 256 image repeats every 32 u, not 128, and the 128 px slide chevrons every 32 u, not 64 as `shaders.py` says. Not changed here (it would change the look of the whole map); worth its own ticket.
- **Cost:** 7208 → 7063 brushes, 11979 → 11953 surfaces, BSP 9 772 892 → 9 679 436 bytes, pk3 +0.3 MB (the image). Mac build (full vis, bspc), before / after: bsp 2 / 1 s, vis 0 / 1 s, light 46 / 48–49 s, bspc 51 / 57–68 s (two after runs; bspc varies with the Mac's load and only lost 161 detail brushes); no leaks.
- **Other markings like it:** none built from many thin prisms. Single 1 u proud strips remain: the 200 m run's start and finish lines on the bowl's track (`circuit.py build_run`, 2 brushes), the shooting spots (`range.py`, 64 u squares) and the run-and-rail lane lines (`range.py`). Solid, large and few: left as they are; if they flicker too, cut them flush or give them `polygonOffset` like O-46's marks.
- **Proof (on the Mac, not the game):** before and after BSPs drawn by a small offline renderer (textures times lightmaps times the default overbright, 24-bit depth buffer, no shadow maps or mipmaps): `build/o54/bsprender.py`, `build/o54/views.sh`, shots in `build/o54-shots/` (not committed), side by side `cmp-{top,high,eye,grazing,far}.png`. After: one round target, centred, crisp edges, same colours.
- **Needs on Titan:** look at the target under preset-high and preset-ultra while moving: no dark smears on the rings.

## O-58 BFG tube: a coiled tube in the air, raced with the BFG — done (needs hands on Titan, below)

A long sealed tube that winds, coils and falls through the air over the park's second row (column k=4, the east one), and a start-to-finish race through it with the BFG. Event `bfgtube` ("BFG tube race"), category `tunnel`, lower time wins, one entry in `olyEventsWeapon` (`g_oly_ev_weapon.c`) on the tunnel races' frame and push rule.

### The tube (`venues/bfgtube.py`)

- **Where:** the plot `park.PLOTS["bfgtube"] = park._plot2(4)` (x 4960–7968, y 14592–22528). `park.py` gains the second row (`PARK2_Y0/Y1`, `_plot2(k)`) and the hull now reaches `PARK2_Y1 + 256`. Lobby pad: lime `oly/pad_lime` (new tint in `PAD_TINTS`) at x -3776, y -1120, south of the aim pad; it lands at the plot's arrival point, where a second lime pad (320 u west of it) goes into the start box. The plot's usual pad back to the lobby stands east of the arrival.
- **Path** (`pieces()`): straight runs and arcs (an arc that climbs is a helix), cut into straight segments of at most 10° or 512 u: the start chute heading north 3 m above the ground (14 m wide), an S-bend north (radius 940, right 60°, left 120°, right 60°, dipping and rising), a 90° bend into the bottom of a **helix of two turns** (radius 940, 1150 u = 36 m up a turn, anticlockwise), out of its top round to the south, and down the east side through a second S-bend to the finish chute, floor 52 m up, east of the start. **758 m** from the start line to the finish on the centre line (24 260 u); z 85 to 3473 (under `ZSKY` 4096).
- **Width:** a regular decagon, corner radius 192 to 384 (**12 to 24 m across**), changing linearly along each piece: 24 m in the bends and at the helix's mouth, 12 m mid-S and on the helix's second turn, 10 m in the finish chute (below).
- **Brushes:** one per side per segment (143 segments, 1430 brushes, plus two end caps), all in one `func_static` with `spawnflags 1` (`_castShadows 1`, `_lightmapscale 2`): no vis cost, and bspc leaves it out of the bots' areas (mbspc's `AAS_ValidEntity` takes a `func_static` unless its spawnflags have 1; the game reads no spawnflags for it). As world brushes (even detail), or a `func_static` without the flag, the 1400 slanted brushes doubled mbspc's brushes and faces and kept it busy for over 8 minutes of CPU, unfinished (48 s CPU for the same map without the tube); the tube's bot flies by its pilot and needs no areas. The game collides with a `func_static` like a wall (a mover that never moves); q3map2 lights it, and `_castShadows` makes it cast shadows (entities cast none by default, so the lamps inside would light the park). A side's brush is its inner face, its outer face 32 u further out, the seams with its neighbours (planes through the axis and the corners, shared) and the ends (the mitre planes between two segments). Each segment's frame is the previous one mirrored in their mitre plane (a discrete rotation-minimising frame), so the decagons meet at every joint; where the width changes the two frustums cut the mitre plane up to 17 u apart, and the joint takes the middle (`_shared_rings`): both brushes share the joint's corners, so seams and ends are the same planes and nothing cracks; an inner face is then up to 6 u off flat at its fourth corner. A twist spread over the tube (under 0.1° a joint) puts a flat side at the bottom of both chutes. Ends caulked (always against a neighbour or a cap); inner faces `base_wall/bluemetal2`, every third ring `base_trim/metal_01_ribbed_trim_blue` (shows the speed), outside `base_wall/concrete_dark`, the finish's end cap lime.
- **Light:** 55 point lights (1400, the BFG's green `0.7 1 0.6`) on the centre line every 14 m; no lamp panels.
- **Compile** (check.sh on the Mac, single threaded, with five other agents building at once, load 10 to 90): bsp 1 s, vis 1–2 s, light 95–117 s, bspc 36–46 s. The other worktrees, with the same load, logged light 42–78 s: the tube's lightmaps (inside and out) and its shadows cost light about half a minute to a minute more; to be timed again on an idle machine. The two helix-and-bend checks and the gate walk add about 3 s to `gen_stadium.py`.
- **Checks** (`validate()`, run by `gen_stadium.py`, asserts): inside the plot and under the sky; the tube's outsides never within 96 u of each other (the helix's coils and the bends under them: +156 u to spare at the closest); and seven runs (the centre line and lines near the walls, 8 u steps) through a Python copy of the game's gate and line rules pass all 42 gates in order, never wide of one, and cross the finish only at the end.

### The rules

- The tunnel races' course rules (`OLY_Tunnel`, `.lap`): armed standing still in the box (3 m, `back` 96), the clock from the start line; the tube coils back past the start line's plane, so as on a lap only the first gate is guarded by "back over the start". **42 gates** every 18 m, each across the whole tube (half width = radius + 64, ±(radius + 160) round the centre); a missed one is a foul. The helix's coils are 36 m apart, out of each other's gates. `OLYS_MAX_GATES` 24 → 64 (the station loader dropped gates past 24).
- **Finish:** the finish line counts 128 u above and below its point, so its chute is narrow (corner radius 160, 10 m) with the point near the middle: anyone flying through crosses it. 16 m of run-off after it, and the last 4 m of the tube are a `trigger_teleport` to the lobby, wall to wall.
- BFG only, infinite, no self damage; only own BFG shots may push (`OLY_TunnelPush`); solo view; round 240 s; both physics.
- **Fair band:** `{"bfgtube", 3000, 3000, 0, 0, 8000}`: 3000 u/s like every weapon event, and a time floor of 8 s (758 m at 3000 u/s is 8.1 s). No height band: the tube climbs 70 m.
- **Texts:** brief "A coiled tube in the air; BFG jump to its end."; rules: the box, every checkpoint, 758 m of S-bends, the helix and the fall, infinite BFG, no self damage, back over the start, a missed checkpoint; howto "Jump and fire at the floor behind you; ride the curves high." Announcer clips `ev_bfgtube` in English and Spanish (only those two generated, so the other clips are untouched).

### The bot (`OLY_BotTube`)

The tunnel bots' start-box logic (`OLY_BotTunnelWith`, shared), then `OLY_BotTubeRun`: towards the next gate, or the one after within 320 u (gates are closer than the tunnel's and the way bends between them), a BFG jump back turned at every landing with the weapon ready (rjtunnel's 50°), forward in the air. No step check: the tube has no steps, and the tunnel's face trace would take a steep wall for one.

Measured (`smoke.sh`, two bots, no fouls): **44.5–47.7 s CPM, 37.3–41.8 s VQ3** (16 to 20 m/s on average; a run at 320 u/s would take 76 s). `smoke.sh` runs it with the tunnel races (course step, 150 s at most) in the band 30–65 s. The first smoke run got no mark: the game's spawn spread (a quarter of the station's width a player, ±156 u for 7 players) put both bots inside the start chute's sloping sides, stuck in solid; the station now lists six spawn points on the chute's flat floor in the start box (`"spawns"`, not part of the station's id).

### Needs on Titan

- Fly it under both physics: is it fun at BFG speed; are the narrow parts (12 m on the helix's second turn, 10 m finish chute) too tight or the wide bends too easy; any lip at a joint (the faces can be up to 6 u off flat where the width changes); does anyone miss the finish line.
- Look from outside (the tube floats with no supports: wanted?) and inside: lights (green, every 14 m: dark patches?), the ribbed rings, texture stretching on the slanted faces, sparkles at the seams.
- The pads: lobby → plot → start box, and the end of the tube back to the lobby.
## O-57 Bobsleigh: an ice chute down from a tower — done (needs eyes and hands on Titan)

The user's ask: an ice slide like a bobsleigh, down from the heights like a water-park slide, wide, with edges that hold the rider in; curves and jumps, banked bends, tubes, bumps and holes to dodge; first to the bottom wins.

- **Venue** (`misc/olympics/stadium/venues/bobsleigh.py`, the park's second row, columns k=2 and k=3: `park.py _plot2()`, `PLOTS["bobsleigh"]`, a teal lobby pad `oly/pad_bob` at (-3520, -512), `HY1` now `PARK2_Y1 + 256`). A start tower in the plot's north-west, the deck at z ≈ 2430 (76 m, under ZSKY), legs under the chute every 1024 u. The chute is a serpentine of four east-west legs and three 180° hairpins (968 u radius, banked 34°), ending on the south leg at ground level, then a grip run-off with two pads (back to the tower, back to the lobby). 22991 u (718 m) on the centre line.
- **Section:** a 448 u flat floor, 192 u corners of 3 facets, walls 384 u high (26 m wide in all); on a bank the section turns about its inner floor edge and the outer wall grows up to 512 u more. A playerclip prism over each rim (768 u, its bottom following the rim) keeps riders in. The middle hairpin is a closed tube (a 6-facet roof, lights inside). Ice is `oly/ice` (`surfaceparm slick`); bumps are a new `oly/bob_bump` (orange, slick).
- **Features:** an unbanked S-bend off the start; on leg 1 two half-width bumps (right, then left); on leg 2 two lava holes 128 u wide at the left and then the right edge; on leg 3 a jump (a 40 u kick, then a 288 u lava gap with the far side 160 u lower) and a bump; on leg 4 a 96 u hole in the middle and a bump. Holes and the gap are lava pits (`_pit`). 12 checkpoints (gates reaching 544 u either side of the centre line, as high as the outer wall: a rider high on a bank still passes).
- **func_statics, not world:** the chute's 3663 brushes (segments and run-off) are 10 `func_static` entities of up to 384 brushes, in course order; the tower, legs and pads stay in the world. As world brushes, mbspc's `-bsp2aas` was still splitting after 20 minutes (O-54 measured about a minute for the whole map) and vis would have had them too. mbspc (netradiant-custom's `AAS_ValidEntity`) leaves a `func_static` with spawnflags 1 out of the AAS (the game ignores the flag), so bots have no areas on the chute; they need none, the pilot follows the station's path. Players collide with brush entities as with the world (traces, `PM_GroundTrace`, the lava's contents via `trap_PointContents`). The entities get `_castShadows 1` (q3map2 leaves shadows off for brush entities by default) and `_lightmapscale 2` (32 u luxels): a brush entity's hidden faces are not culled as the world's are, and light went from 49 s without the chute to 328 s with it at 16 u luxels (176 s as world brushes), 168 s at 32 u (Mac, one thread each, same .map, measured side by side in `build/o57/lt/`).
- **The rules** (`OLY_Bobsleigh`, `g_oly_ev_course.c`): the timed course from the start line to the finish, a missed checkpoint is a foul. Into the lava: back to the last checkpoint passed (the start line before the first), pushed off along it at `OLY_BOB_RESTART` 320 u/s, the clock runs on. (A still rider on a slope under about 9° never moves in Quake: `PM_Friction` zeroes a ground speed under 1 u/s even on slick, and gravity adds less than that in a frame.) It is a lap (`.lap`): the west hairpins pass behind the start line.
- **The path:** the station file has a new `"path"` (`OLYS_MAX_PATH` 128 points, read and saved by `g_olympics_stations.c`, not part of the station's id): the line the bot follows, the centre line moved aside for holes and bumps (`_path()`).
- **The bot** (`OLY_BotBobsleigh`): in the box as the slide lap's (`OLY_BotStartBox`, split out of `OLY_BotSlideLap`), then `OLY_PathAim` (a point 0.3 s ahead on the path) and `OLY_BobWishYaw` (`g_olympics_marks.h`): on ice the only control is sideways, so it steers its drift across the path (back to the line no faster than it can stop there), strafes for speed on the line up to 1100 u/s, and coasts past it. Tested in `tests/olympics_records_regression.c` (`TestBobPilot`).
- **The simulator** (`misc/olympics/stadium/bobsim.c` and `bobsim_world.py`): the chute's brushes (with q3map2's axial and edge bevels) traced as `cm_trace.c` does, the game's `bg_pmove.c` at 8 ms steps, the event's rules. Build and run lines are in its header. Results:

  | pilot | VQ3 | CPM |
  |---|---|---|
  | bot (strafes to 1100) | 27.3 s, top 1205 u/s | 24.2 s, top 1296 u/s |
  | steer only (no strafing) | 31.4 s | 31.9 s |
  | strafe at any speed | 26.1 s, top 1330 u/s | 24.0 s, top 1311 u/s |
  | no keys after the start | stops in the second hairpin after a fall | 35.2 s |

  No missed checkpoints, no falls for the steering pilots, and no frame with the feet over a rim for any. With no keys at all under VQ3 the rider falls into a leg 2 hole, restarts at 320 u/s and comes to rest in a crease of the next hairpin's bank; a key frees it.
- **Lessons from the sim** (kept in the geometry): a bank flip in an S-bend makes a valley (S-bends are flat); bank eases must be long (768 u); a sub-unit ledge stops a sled in the air going up (no step-up with vz > 0), so faces are planar to 0.1 u; full-width bumps throw riders and lose speed on landing (now half-width, to dodge); a hole needs about 1536 u of lead (48 m) for a rider to move across to its free side.
- **Cost** (check.sh on the Mac, loaded by other agents' builds): 10769 BSP brushes (+3696), 39 models, 33259 meta surfaces; BSP 17.5 MB (lit), pk3 12.2 MB; bsp 2 s, vis 1 s, light 202 s, bspc 52 s, no leaks.
- **In the game** (smoke, two bots): CPM 24.8 and 25.1 s, VQ3 30.9 and 35.5 s (bobsim's VQ3 bot: 27.3 s with no fall; the slower ones likely took a lava hole).
- **Fair band:** `{"bobsleigh", 2000, 2000, 128, 0, 15000, qtrue}` (flags only). **Smoke:** bobsleigh in the course step, bounds 20–42 s. **Announcer:** `ev_bobsleigh.wav` in en and es (generated with `say` on the Mac).
- **Not verified:** how it feels and looks in the game (the sim is the chute alone, on its own brushes, not the compiled BSP: q3map2's splits may leave seams the sim does not have), the tube's lighting, the bots' times in the real game (the smoke step checks them), and draw cost at the top of the tower looking down at the whole chute.
- **Needs on Titan:** ride it under VQ3 and CPM: the banks hold at speed, nothing snags (seams between facets, the hairpin ease-in), the jump lands, the holes read as holes (lava glow), the tube is lit; the frame rate from the tower deck.
## O-55 Skate halfpipe: pump from wall to wall down a slide-floor pipe — done (needs hands on Titan, below)

The user's idea: a skate event in a halfpipe where you build speed; the pipe goes gently downhill along its length, you start at the top end and always slide down, but from side to side; the floor is the slide floor (O-44b, accelerates when you strafe), not ice; the contest is the highest point you reach, by pumping up one wall and the other; going back uphill is penalised. Event `halfpipe`, title "Halfpipe", category `movement`, higher is better, metres, gauntlet, round 180 s.

### Can you pump on a slide floor? (`misc/olympics/stadium/slidesim.c`, new `pipe` mode)

- Quake has no pumping in the skater's sense (no work against the curve). What gains energy is the slide floor: strafing on slick ground accelerates with `pmove_SlickAccel` (4 for this round, up to 2000 u/s, as the slide lap), and only on **walkable** ground (normal z 0.7 or more: up to 45°). The walls turn that speed into height; every crease costs a little (the slide move clips the speed into the next plane). So each pass across the bottom, strafing toward the wall ahead, adds height, and the walls give it back. That is the event's "pumping".
- `slidesim <vq3|cpm> pipe`: the halfpipe as brushes (each a convex cross-section swept down the slope, with q3map2's axial and edge bevels) traced as `CM_TraceThroughBrush` does, under the game's own `bg_pmove.c` with 8 ms steps and the presets. `PIPEPOLICY` picks the driver: `bot` (the game's pilot, deciding every third step as at sv_fps 40), `best` (each step the keys and view that most raise the across energy, no keys in the air), `bestair` (keys in the air too), `none`.
- **A trap found on the way:** with the walls in 16 strips (5.3° apart) every run stuck at about 9 m. `PM_SlideMove` treats a plane whose normal is within 8.1° of one it already has (dot above 0.99: here the steep strip it leans on, its `groundPlane`) as the same plane: it nudges the velocity instead of clipping it, and the player sits in the crease while gravity eats the speed. Every crease must be wider than 8.1°, the wall's too: the profile is a flat bottom and 9 strips at 9°, 18° ... 81°, then the vertical wall (8.7° to 9.2° after rounding to whole units; `halfpipe.py` asserts at least 8.5°). Any future curved surface players ride needs the same rule.
- Numbers, the final pipe, from the start line at 320 u/s, 45° across, to the finish 6400 u down:

| driver | 5 s | 10 s | 20 s | at the finish | top speed |
|---|---|---|---|---|---|
| bot (OLY_BotHalfpipe), VQ3 / CPM | 12.0 m | 22.6 m | 33.6 m | **34.6 / 34.7 m** in 28.2 s | 1425 u/s |
| best strafe each step, VQ3 / CPM | 22.6 m | 39.1 m | 49.8 m | **52.7 / 53.6 m** in 38–39 s | 1715–1725 u/s |
| best strafe, keys in the air too (VQ3) | | | | 39.2 m in 45.7 s (pushing off a wall throws you across the pipe) | 1362 u/s |
| no keys | | | | 1.0 m in 12.3 s | 842 u/s |

  VQ3 and CPM are the same on the ground (CPM changes only the air); the bot never uses the air. A human using CPM's air control on the walls might do better than the `best` driver; nothing here measures that.

### The venue (`venues/halfpipe.py`; `park.py`: the second row)

- **Where:** the park's second row (new `PARK2_Y0` 14592 to `PARK2_Y1` 22528, `_plot2(k)`, `HY1` now `PARK2_Y1 + 256`), plot k=0 (west, x -7968 to -4960). The pipe runs north along the plot's middle (x -6464).
- **Profile:** flat bottom 768 u (24 m) with a yellow centre line, 9 strips of 128 u a side (above), vertical walls from 749 u to the coping at 1280 u (40 m) over the floor, a rail on top and 160 u of wall top behind it. 2266 u (71 m) wall to wall. All riding faces are the slide floor (`oly/slick`, surfaceparm slick).
- **Along:** a 640 u concrete deck (grip, the start box) at the south end, the start line, 6400 u (200 m) of pipe going down 384 u (0.06, 3.4°) in 8 sections, the finish line, 640 u of concrete run-out, end walls. Floor at the start line z 448, at the finish 64.
- **Built of columns:** each strip is a brush from its riding face down to the ground, so the pipe is solid, with no hollow under it, and neighbours share their sides. Playerclip over both wall tops from the coping to the sky (and over the end walls): nobody leaves over the lip, and a player above the coping is still over the pipe. Every brush is detail.
- **Pads:** purple (`oly/pad_purple`, 0.6 0.35 0.9; was pink until merged with O-56, whose pads are pink) in the lobby at (-3776, -672) to the deck; `park.py` has `ARRIVAL_Z` (the deck's height) so its arrival and its pad back to the lobby stand on the deck instead of the ground. A pink pad near the end of the run-out takes you back up to the deck.

### The rules (`g_oly_ev_course.c` OLY_Halfpipe)

- Armed standing still on the deck (the station's start box: `back` 576, the pipe's whole width), the run starts over the start line.
- **Height:** each frame, the origin's height over the floor right under it: the station's start and finish both stand on the floor, which goes down evenly between them (`OLY_HalfpipeFloor`), so no new station fields. The best counts. Above the coping counts too (the clip keeps you over the pipe); outside the station's width (impossible with the clip) is a foul.
- **Uphill:** every unit the player moves back toward the start along the pipe's axis is added up and taken off the height at the end (1:1). Back behind the start line ends the run, as in the courses.
- **End:** over the finish line's plane (anywhere: up a wall too) the mark is the best height less the uphill; the console line says both. 45 s after the start without reaching it is a foul ("too slow"), so the pipe is ridden downhill as the user asked (the bot takes about 28 s, the `best` driver 38 s; staying at the top would buy unlimited passes).
- Slide floor as the slide lap: `.slickAccel` 4, `.slickAccelSpeed` 2000 (`OLY_RoundSettings`), so the records key carries them.
- **Fair play:** `{"halfpipe", 2500, 2500, 0, 75000, 0, qtrue}`: speed 2500 u/s (the sim's best 1725), a mark above 75 m flagged (the sim's best 53.6 m), replayed (pure movement).

### The bot (`OLY_BotHalfpipe`)

On the deck it stands until armed, then leaves at 45° off the axis (left or right by client number). On the run, on walkable ground, it slide-strafes like the slide lap's bot (`OLY_SlickStrafeAngle` off its velocity, up to 2000 u/s) to the side that turns it toward the wall ahead and 200 u/s down the pipe; in the air and on the steep part, no keys, looking along its velocity. After the run it lets the slope carry it to the run-out, stops there and `OLY_BotBackToStart` respawns it on the deck. Smoke (`smoke.sh`, with the movement jumps; Sarge's marks): **31.9 m VQ3, 32.8 m CPM, 34.7 m with the Steam config** (an earlier CPM run: 35.2 and 34.6 m), close to the sim's 34.6–34.7 m; it wants 26–42 m. Each run also logs its mark like the jumps (`OLY_AnnounceJump`: "Olympics: mark halfpipe active ..."), with the uphill taken off shown in the chat line.
- **Compile** (Mac, full vis, bspc): bsp 1 s, vis 1 s, light 44 s, bspc 73 s (O-54: 46–49 and 57–68 s); no leaks.

### Needs on Titan

- Ride it under both physics: does strafing at the bottom feel like pumping? Is 45 s and 200 m right, is the slope noticeable? Do the 9° creases show or bump (they should be smooth to ride; the clip at the coping)?
- Try to stick: lean on a wall strip and push into the next one, high and low; the finish line high on a wall (the run-out's flat start is a 3.4° crease under the walls, after the finish).
- Try to cheat: back uphill (the penalty in the console line), over the coping (clip), standing on the walkable lower walls on the deck to drop in higher (allowed: it is inside the start box).
- Look: the pipe from the deck and from the run-out, the yellow centre line, the coping rail, the pink pads; light and shadow on the long walls.
## O-56 Rocket stacking: a wall and a ramp — done (needs hands and eyes on Titan, below)

The user: run (strafe) up to 1000 u/s, the rocket's speed, so the rockets you fire stay with you and all hit at once; a long smooth run-up with time for 5 rockets or more; two events, one ending in a wall (exit speed) and one in a 45° ramp (height); only what happens from the hit at the wall or ramp on is measured; a very high map.

- **Events** `stackwall` ("Rocket stack, wall", m/s) and `stackramp` ("Rocket stack, ramp", m), category `rocket`, higher wins, solo view, 240 s rounds. One frame (`OLY_Stack`), one push rule (`OLY_StackPush`) and one bot (`OLY_BotStack`) in `g_oly_ev_weapon.c`, two table lines.
- **The rocket's numbers (verified in the code):** `g_velocity_rl` 900 (VQ3) / 1000 (CPM); a rocket's push on its owner is 5 × knockback u/s, knockback = splash damage (100 × (1 − distance / 120), the bolt's fixed `splashDamage` 100) × `g_knockback_rl_self` (1 / 1.1), capped by `g_max_knockback` (200 / 160): **500 u/s (VQ3) or 550 (CPM) at most per rocket**, and each rocket is its own `G_Damage`, so they add up. Fired at the rocket's speed, a rocket rides 19 u ahead of the player's centre at eye height (measured), 4 u in front of the box: when the stack goes off at the wall each rocket pushes about 527 u/s (CPM).
- **Run-up: a slide floor capped at the rocket's speed.** The run-up is O-44b's slide floor (`.slickAccel` 4) with a new `.slickAccelSpeed` value, `OLY_SLICK_ROCKET_SPEED` (-1): `OLY_SlickAccelSpeed()` (g_gametype_olympics.c) resolves it to `g_velocity_rl` for the round setting and the key's hash. Strafing on it gains speed fast up to the rocket's speed and only as in the air past it, and with no friction a player who stops strafing coasts at exactly that speed (the bots sit at 901 / 1001-1002 u/s). Strafe jumping to 1000 u/s in 8 ms steps takes far more than the lane (O-53b: 792-804 u/s after 124 m), so a plain floor would have made the event a strafe-jump event.
- **Rules:** stand still in the start box, cross the line; 8 rockets an attempt (`.loadout.ammo`), no self or fall damage. Only the player's own rockets may push; before the stack zone (12 m painted before the wall or the ramp's foot, `OLY_STACK_ZONE`, the station's `zone` point) any rocket boost is part of the run-up. The first push of an own rocket while inside the zone starts the measure: the wall, the top speed away from the wall (along the lane) within 0.4 s; the ramp, the feet's highest point above the lane until falling (or landing, 20 s at most). A rocket fired after that first push and pushing the player is a foul ("a rocket fired after the stack hit"); late rockets of the stack still count. 30 s with no hit in the zone is a foul. A log line `Olympics: stack <event> <client> fired N hits N value V` for every measured run.
- **Venue (`venues/stack.py`, park second row, column 1, `park._plot2`):** two lanes 20 m wide, 32 m apart, running north: a 3 m concrete start box with its pen, 201 m of slide floor with white edges, the 12 m zone in yellow and slide stripes (all slick, flush), then a 32 m concrete wall 8 m thick (west lane) or a 45° ramp 16 m high (east lane, its back flush with the plot's end). A height scale beside the ramp up to the sky (2 m bands to 64 m, 8 m bands above, detail). Pink pads (`oly/pad_stack`): lobby (x -3776, y -896) to the arrival between the lanes, and one beside each lane 24 m before its end back to its start box.
- **The second row (shared):** `park.PARK2_Y0/PARK2_Y1` (14592-22528), `_plot2(k)`, `HY1 = PARK2_Y1 + 256`; plot `"rocketstack"` with its pad, colour and plan entry.
- **The sky: `kit.ZSKY` 4096 → 16384 (512 m).** The ramp's highest possible mark: 8 rockets at 550 u/s straight up plus the ~500 u/s of the climb, (4900 u/s)² / 1600 = 15000 u (469 m); the lid must stand over that plus the player's box. The pushes the bot gets at the ramp go up about 29° (it reaches 37-108 m); a player who gets to the ramp just ahead of their stack is pushed steeper. Checked: nothing else reads ZSKY (only the hull in gen_stadium.py; the rocket high jump bot looks for 1024 u of open sky); vis unchanged (no z chopping: `_blocksize 1024 1024 0`, 2 s); the light grid (256 u cells) grows from about 1.2 to 4.1 MB of the BSP (12.5 MB in all); light 51 s → 71-78 s on the Mac (same geometry, ZSKY 4096 against 16384; 78 s in check.sh), bspc unchanged (49-65 s, varies with load). The sky is a skybox: its look does not change with the height.
- **Bot (`OLY_BotStack`):** the slide lap's way of arming and leaving the box; strafes on the slide floor toward the lane's middle (`OLY_SlickStrafeAngle`) up to the rocket's speed, then faces straight down the lane, steers the velocity onto it with the forward and side keys (`OLY_BotSlickSteer`, at most 40 u/s sideways back to the middle) and fires every time the launcher is ready until 64 u before the zone. It needs about 1400 u of floor to reach the speed, so under CPM it fires 7 rockets (the 8th would be inside the zone), under VQ3 8.
- **Measured (two bots, skill 1; every measured run of three short bot rounds and of check.sh's CPM and VQ3 smokes):** `stackwall` **72.7-117.1 m/s CPM, 79.7-117.1 m/s VQ3**; `stackramp` **37.0-107.5 m CPM, 41.1-67.9 m VQ3**. The spread is how the stack meets the wall: when the bot touches the wall a frame before its rockets go off, they go off against it at full strength (8 × 496 u/s VQ3: 113-117 m/s); a frame later, 19 u away, about 80 m/s. smoke.sh's `bot_bounds`: 60-140 m/s and 25-180 m; `stack_events` joins the step-through, solo and bot lists (both physics).
- **Fair-play bands (`olyFairRules`):** the limits above: speed 4400 (VQ3) / 4800 (CPM) u/s, `stackwall` above 140 m/s (8 × 550 = 4400 u/s = 137.5 m/s) and `stackramp` above 480 m are flagged.
- **Announcer:** `ev_stackwall` / `ev_stackramp` clips in English and Spanish ("Cohetes apilados: muro / rampa"); only those four files were generated.

### Needs on Titan

- Play both under CPM and VQ3: does the slide floor feel right as a run-up (reaching rocket speed, then coasting), do 8 rockets fit for a human (the bot gets 7 under CPM), how hard is it to keep them together, the wall's exit and the ramp's flight.
- Look: the lanes, the striped zone, the wall, the ramp, the height scale up into the sky (its 8 m bands), the pink pads, the lighting of the second row; the view straight up from 100+ m (the lid at 512 m, the skybox).
- The 8 m bands of the scale are coarse above 64 m: say if marks there need a finer scale.

## O-59 Controlled fall: domes and a clock instead of levels — done (needs eyes on Titan)

The user: "the controlled fall is a bit silly, everyone always makes the same time; make the upper platforms hemispheres so you have to control where you land".

- **Why every mark was the same.** The mark was the lowest platform reached (`level * 1000`, unit "levels"), and time did not count at all. The flat tower was easy: a walk off each square at full speed lands safely whatever the line. `jumpsim.c drop` on the old layout (boxes, same pilots as below): the flowing pilot, a "stop dead, walk back to the middle, look 0 / 0.3 / 0.8 s, run" pilot and pilots aiming up to 48 u off all reached the bottom (VQ3: 30/30 at 16, 32 and 48 u off for the flowing one): **8 levels for everyone**, whether the descent took 8.7 s or 18.1 s.
- **Geometry (`venues/jumps.py`).** The top stays a flat 12 m square. Below it 8 domes, each a half sphere of 16-sided frustum brushes (rings at 0, 15, 30, 45, 60, 72, 84 degrees up, flat above 84: a cap of 0.1 of the radius) on an 8-sided white column of half the radius (so a slide off the side falls clear to the grass). Radii 128 → 72 u (8 m → 4.5 m across). Rings from 45 degrees up are walkable (normal z 0.79 and more) and yellow (`oly/pad_yellow`); the rest are white and too steep to stand on (normal z 0.61 and less): a landing there slides off. Each dome's centre is the previous rim (0.71 of its radius; the top's edge for the first) plus a flight of 240 / 176 / 176 / 168 / 168 / 160 / 160 / 152 u, in turn 20 east, then 35, 35, 40, 40, 45, 45, 45 degrees west and east of north: every dome is a turn of 70-90 degrees. Heights: from each cap's rim 208 u (`DR_FALL`) down to the next top, 224 from the top to the first, the last top 448 above the paving; the top is at 2340 (was 2240). 57 detail brushes (was 9). `python3 -m venues.jumps dropsim <file>` writes the start, the domes and every brush's planes (plus axial bevels) for the simulator.
- **Rules (`g_oly_ev_jump.c MJ_Drop`, version 2).** The mark is the time, lower is better, 2 decimals: from the command in which the player leaves the top to the one that lands on the last dome (command time, as the sprint's). A hurt landing, a landing anywhere but the next dome, 5 s standing still or 60 s end the try with no mark ("missed dome 4", "4 of 8 domes"). Each dome shows "Dome k of 8" and the time so far. `OLY_DropLanding` (`g_olympics_marks.h`) now knows domes: on one is within its radius (+16 for the box) round its centre, between its top and a radius below (only the cap can be stood on); the top keeps its 2 u check. Hurt is unchanged (`MOD_FALLING` during the try): PM_CrashLand's delta over 42 (5 health). A run off a rim at 320 u/s leaves the 37.5 degree slope already falling at about 195 u/s, so landing on the next top gives delta 36-39 and landing further down its cap more: the lower you land, the closer to hurting. A jump off the top hurts (224 + 45 u); a jump off a dome only lands safely right on the next top.
- **Records.** The key's rule version is now `r2` (`drop@oly_stadium~<station hash>#r2-<physics>`), and the station hash changes with the gates anyway: old level marks stay in their old pool and the new times start fresh (the O-53 way: the key's rules part changes, nothing is migrated or deleted).
- **Numbers (`jumpsim drop`, 8 ms steps, decisions every 24 ms like a bot's frame; ms):**

  | pilot | VQ3 | CPM |
  |---|---|---|
  | flowing line (the bot): land near each top, turn and run off at the next | 7328 | 7216 |
  | same, aiming 32 u to the inside of each turn (cutting corners) | 6680 | 6616 |
  | stop dead on each dome (braking), walk back to its top, run | 10680 | 10464 |
  | same, and look 0.3 s before running | 12552 | 11632 |
  | same, and look 0.8 s | 16080 | 15160 |

  A good run beats an average careful one by 5 s on 7 (40-70 %), and cutting corners buys another 0.5-0.7 s at a risk. Precision matters (flowing pilot, a random aim error each dome, up to r u in any direction, 40 runs): r = 16: 40/40 clean in both; r = 32: 18/40 VQ3, 38/40 CPM; r = 48: 14/40 VQ3, 31/40 CPM. Failures are mostly slides off the small lower domes, some hurt landings low on a cap. VQ3's weak air control is why it is the harder one: the line is set on the cap, not in the air. The bot's pilot lands within 10 u of every top at 8, 24 and 48 ms decisions, 20/20 at 8 u of aim error.
- **Bot (`MJ_BotDrop`).** On a dome it runs at the next top at 320 u/s, pushing toward the missing velocity (so a landing's leftover speed is turned or braked first, not carried off the cap's side; the old pilot, aiming straight at the next centre, landed at 450 u/s, could not turn and missed); in the air it steers the fall onto the top (`MJ_BotSteer`). The simulator's "flow" pilot is the same code. Smoke band: 6000-11000 ms. Fair band: `scoreFloor` 5000 ms (the falls alone take about 4.6 s).
- **Text.** Brief "Down the tower dome to dome against the clock, unhurt."; the rules say only the yellow cap holds, the sides slide you off, landings further from a top hurt more, the time counts; howto "Land near each top and keep running at the next one. Never jump." README row updated.
- **Needs on Titan:** walk the tower in both physics: the domes read as domes (16 sides, lightmaps on the rings), yellow caps visible from the dome above, a landing on the white side slides off, and the time feels fair. Bots in a practice round should post 7-8 s.

## O-60 Texture audit: trims and one-off images misused as tiles — done (needs eyes on Titan)

The user (screenshot of the weapon tunnel): the plasma/rocket/BFG tunnel's walls use a texture meant to be applied once at the foot of a wall (an old, dirty, rusty edge) as a tile, and it looks bad; are there more like it?

- **How the map maps textures.** Every face is world aligned at 0.5 u a texel (`kit._brush`), so a stock 256 px image repeats every 128 u; only `kit.fitted()` faces differ. Stock images come from the QL `pak00.pk3` (`QL_BASEPATH`), which q3map2 reads; none of them is missing in bsp.log (only `oly/*` are, the O-54 64×64 issue).
- **Audit.** Every texture the generator uses (`kit.T`, the literals in the venues, `shaders.py`): the stock images were pulled from `pak00.pk3`, tiled 2×2 and looked at, along with their shader stages, then each was checked where it is used (face sizes, alignment). Our `oly/*` images were checked the same way (all tile, except the `oly/target` bullseye, which is a sprite the game draws, not a map face).
- **Changed (3):**
  - `tunnel_wall`: `base_wall/concrete_darktrim_blue` → `base_wall/metal_lighttone`. The old image is a band of concrete with a rusty trim along its top and bottom; tiled on the 16 m (512 u) walls it put a rust band every 4 m, four up each wall. `metal_lighttone` (512 px, so one repeat each 256 u) is a plain light grey metal with no band and no visible repeat; q3map2 finds its image (the shader's editor image `metal_lighttone_ed.tga` is not in the pak, and q3map2 falls back to the shader name's jpg: the renders show the right scale). The walls lose the blue; `cobalt_gray` (dark, plain) was the other candidate, `concrete`/`concrete1` show a blotchy repeat grid, every other blue base_wall image has a band or a panel edge (`wall-mock.png`). Putting the old trim once at the wall's foot would mean splitting every wall brush in two (geometry), so not done here.
  - `ice` (the basement icefall's rings, top and sides): `base_wall/chrome_env` → `oly/ice`. `chrome_env` is an environment map image (stock shaders use it with `tcGen environment`); with no shader of its own it was drawn flat, a black and white blotch pattern (the common/slick layer on top is nodraw, so the tops showed it too). Now the same ice as the rink (O-28). Its `surfaceparm slick` changes nothing: the tops already lie under the slick layer and the sides are walls. The O-54 64×64 issue makes this ice repeat every 32 u, as on the rink.
  - The jump pads (`sfx/bouncepad01_block17`, one pad ring per 256 px image): world aligned, the basement ice pad (`basement.py`, x −320..−192, off the 128 u grid) and the pad long jump's pad (`infield.py`, 128×160, off the grid) showed four quarter rings. `kit.fitted()` now takes the image's size (`px`, `kit.JUMPPAD_PX` = 256 for this stock image) and a rectangle; each pad top shows its one ring centred (the long-jump pad's ring is stretched 25 % across the runway to fill 160 u). The trampoline pads were on the grid by chance; they use `fitted()` too now (identical result). The basement pad's 16 u sides are `basefloor` instead of ring slices. `tr_target`'s numbers are unchanged.
- **Looked at, left as they are:** `rock` `base_wall/basewall03` (basement walls, 640 u): stacked panel courses with a rail between rows, made to repeat vertically; reads as panelling. `ceiling` `basewall02`: framed panels that tile both ways. `tower` `base_support/support1shiny`: a 32 u wide support strip on masts, ribs, stays, floodlight columns and heads and the RJ scale's posts; a support texture on supports, cut at odd widths on the 49 u octagon sides and the 48 u posts but not wrong. `rail` `base_trim/border11`: a trim strip on 6 u hurdle posts. `lamp` `base_light/ceil1_38`: a 32 px light tile meant to repeat (floodlight heads' undersides). `band_a`/`hurdle`/`tunnel_step` `cautionstripes_01`, `band_b` `bluemetal2`, `plaza`/`apron` `concrete`, `stands` `concretefloor1`, `lobby`/`tunnel_top` `clang_floor`, `basefloor` `metfloor1`, `tunnel_floor` `diamond2c`, `tunnel_ceiling` `concrete_dark`, `grass`, `lava`: seamless tiles. The rpcombo start's striped strip (`tower.py`, `hurdle`) is meant to be stripes.
- **Cost:** no geometry change (same brushes); BSP 9 727 724 → 9 728 552 bytes (Mac, no bspc).
- **Proof (on the Mac, not the game):** a new small offline renderer (O-54's `build/o54` was gone with its worktree): `build/o60/bsprender.py` (planar and triangle surfaces, image times lightmap times 2, perspective correct, nearest texel, float depth buffer; no shader stages, no mipmaps), `build/o60/views.sh` (the camera spots), `build/o60/cmp.py`. Shots in `build/o60-shots/` (not committed): `o60-before-after.png` (tunnel ×3, icefall ×2, basement pad, long-jump pad, trampoline pad), `shots-{before,after}/`, the image sheets `stock-tiled.png`, `oly-tiled.png`, `cand-wall.png`, `wall-mock.png`.
- **Needs on Titan:** walk the weapon tunnel (do the plain walls look right, or would `cobalt_gray`, or a trim band once at the foot, be better?), the icefall rings, and the pad long jump's and the basement's pads (the jumppadsmall glow stage is now centred on the ring).
