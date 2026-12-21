# Showcase look

Every capture uses **`showcase-v1`** (`/home/j0n3/showcase/tools/looks/showcase-v1.json`, copy in `showcase/kit:titan/tools/looks/`) unless its shot spec names another `look`. The film's rule is *everything on, minus one*: the base is the full OpenQL look and a comparison toggles only the PR's cvars (the spec's variants).

## Is it everything on?

`showcase-v0` was the cine preset v6 (2026-12-16) and was **not** the full look in b92d2f24: `r_effectsStatus` reported 9 effects off (contact shadows, SSGI, TAA, volumetric light, caustics, lens flare, soft beams, beam lights) and several cvars it did not set were off too (r_dlightShadows, r_wetness, r_parallaxGrazing, cg_impactDebris, cg_lampInsects). `showcase-v1` adds them. `r_effectsStatus` with v1 on ts_ca1: **29 on, 0 FAIL, 1 off (r_ssao: replaced by r_ao 2), 3 n/a** (no cube maps / light beams / light cones on that map).

Decisions to confirm: `r_lava 3` (crust simulation, the top mode), `r_lensDirt 1` (scale 0-4), `r_enableBloom 0` (QL's stock bloom runs after tone mapping on the graded image and turns every explosion into a white disc; it is not one of the 14 PRs), weapon styles left classic (rail/lightning/plasma/gauntlet defaults) until you pick.

## Never on screen

`cg_draw2D 0` (no HUD, crosshair, names, chat, centerprints, scoreboard, demo HUD: all of them are drawn by CG_Draw2D, which returns at once), `cg_drawSprites 0` (no chat balloon, medals, frozen/flag/POI markers above players: the 3D sprites of CG_PlayerSprites), `cg_drawCrosshair 0`, `cg_drawGun 0`, `cg_teammateNames 0`, `cg_enemyCrosshairNames 0`, `cg_teammateCrosshairNames 0`, `cg_drawDemoHUD 0`. The console's notify lines are only drawn while typing a message (Con_DrawNotify), never in a demo capture. Player models themselves stay (forced bright-green enemy model with outline, from the cine preset).

## Added in v1 over v0

| cvar | v1 | kind |
|---|---|---|
| `r_contactShadows` | 1 | latched (+set at launch) |
| `r_ssgi` | 1 | latched (+set at launch) |
| `r_dlightShadows` | 1 | latched (+set at launch) |
| `r_wetness` | 1 | latched (+set at launch) |
| `r_lensFlare` | 1 | latched (+set at launch) |
| `r_parallaxGrazing` | 1 | latched (+set at launch) |
| `r_taa` | 1 | latched (+set at launch) |
| `r_softSprites` | 1 | latched (+set at launch) |
| `r_lava` | 3 | live |
| `r_dlightVolumetric` | 1 | live |
| `r_lensDirt` | 1 | live |
| `r_softBeams` | 1 | live |
| `r_beamLights` | 1 | live |
| `cg_lampInsects` | 1 | live |
| `r_caustics` | 1 | live |
| `cg_impactDebris` | 1 | live |
| `cg_drawSprites` | 0 | live |
| `cg_drawCrosshair` | 0 | live |
| `cg_teammateNames` | 0 | live |
| `cg_enemyCrosshairNames` | 0 | live |
| `cg_teammateCrosshairNames` | 0 | live |
| `cg_drawDemoHUD` | 0 | live |
| `r_enableBloom` | 0 | live |

## Everything v1 sets

### Latched (renderer start)

| cvar | value |
|---|---|
| `r_hdr` | 1 |
| `r_ext_framebuffer_multisample` | 8 |
| `r_ssao` | 0 |
| `r_ao` | 2 |
| `r_dlightMode` | 1 |
| `r_sunShadows` | 2 |
| `r_drawSunRays` | 1 |
| `r_cubeMapping` | 1 |
| `r_edgeChip` | 1 |
| `r_ext_texture_filter_anisotropic` | 1 |
| `r_ext_max_anisotropy` | 16 |
| `r_flares` | 1 |
| `r_drawSun` | 1 |
| `r_lodCurveError` | 10000 |
| `r_simpleMipMaps` | 0 |
| `r_marksOnTriangleMeshes` | 1 |
| `r_normalMapping` | 1 |
| `r_specularMapping` | 1 |
| `r_genNormalMaps` | 1 |
| `r_mapOverBrightBits` | 1 |
| `r_film` | 1 |
| `r_dof` | 1 |
| `r_waterRefraction` | 1 |
| `r_depthHaze` | 1 |
| `r_shockwave` | 1 |
| `r_heatHaze` | 1 |
| `r_contactShadows` | 1 |
| `r_ssgi` | 1 |
| `r_dlightShadows` | 1 |
| `r_wetness` | 1 |
| `r_lensFlare` | 1 |
| `r_parallaxGrazing` | 1 |
| `r_taa` | 1 |
| `r_softSprites` | 1 |

### Live

| cvar | value |
|---|---|
| `r_fastSky` | 0 |
| `cg_draw2D` | 0 |
| `cg_drawGun` | 0 |
| `r_postProcess` | 1 |
| `r_toneMap` | 1 |
| `r_autoExposure` | 1 |
| `r_dofFocus` | 0 |
| `r_dofRange` | 600 |
| `r_dofStrength` | 0.25 |
| `r_waterRefractionStrength` | 0.5 |
| `r_waterRefractionScale` | 48 |
| `r_waterRefractionSpeed` | 1 |
| `r_depthHazeAmount` | 0.1 |
| `r_depthHazeNear` | 0 |
| `r_depthHazeFar` | 1600 |
| `r_playerShadows` | 1 |
| `r_playerShadowSoftness` | 0.5 |
| `r_playerShadowStrength` | 0.7 |
| `r_pshadowDist` | 128 |
| `r_sunShadowScale` | 0.7 |
| `r_ambientScale` | 2 |
| `r_sunShafts` | 1 |
| `r_sunShaftsStrength` | 0.6 |
| `r_ssr` | 1 |
| `r_ssrF0Scale` | 2.5 |
| `r_ssrIntensity` | 0.6 |
| `cg_lightFx` | 1 |
| `cg_lightFxRailBeam` | 1 |
| `cg_smoke` | 2 |
| `r_smokeVolumeQuality` | 3 |
| `r_smokePrewarm` | 3 |
| `r_smokeOpacity` | 0.5 |
| `r_smokeTurbulence` | 1 |
| `cg_muzzleSmoke` | 1 |
| `cg_shotSmoke` | 1 |
| `cg_smokeRadius_RL` | 32 |
| `cg_smokeRadius_GL` | 64 |
| `cg_smoke_SG` | 1 |
| `r_lava` | 3 |
| `r_lavaLook` | 2 |
| `cg_lavaSmoke` | 1 |
| `cg_lavaBubbles` | 1 |
| `cg_lavaLights` | 1 |
| `com_blood` | 1 |
| `cg_blood` | 1 |
| `cg_useQ3gibs` | 1 |
| `cg_gore` | 2 |
| `cg_goreQuality` | 2 |
| `cg_goreRun` | 1 |
| `cg_goreWater` | 1 |
| `cg_goreMask` | 1 |
| `cg_goreMarkTime` | 20000 |
| `cg_deadBodyFade` | 1500 |
| `cg_shadows` | 1 |
| `cg_brassTime` | 2500 |
| `cg_marks` | 1 |
| `cg_impactMarkTime` | 10000 |
| `cg_impactSparks` | 1 |
| `cg_lightningImpact` | 1 |
| `cg_muzzleFlash` | 1 |
| `cg_simpleItems` | 0 |
| `cg_bubbleTrail` | 1 |
| `cg_itemFx` | 7 |
| `cg_railTrailTime` | 1500 |
| `cg_ambientParticles` | 1 |
| `cg_eventFxTeleport` | 1 |
| `cg_eventFxImpacts` | 1 |
| `cg_eventFxRail` | 1 |
| `cg_eventFxLightning` | 1 |
| `cg_eventFxJumpPad` | 1 |
| `cg_explosionShake` | 0 |
| `cg_forceEnemyModel` | keel/bright |
| `cg_forceEnemySkin` | bright |
| `cg_forceTeamModel` | sarge/pm |
| `cg_enemyUpperColor` | 0x2a8000FF |
| `cg_enemyLowerColor` | 0x2a8000FF |
| `cg_enemyHeadColor` | 0x2a8000FF |
| `cg_enemyOutline` | 1 |
| `cg_enemyOutlineColor` | 0x39FF42FF |
| `r_filmLut` | natural |
| `r_filmLutStrength` | 1 |
| `r_filmLutPerMap` | 0 |
| `r_filmContrast` | 0.1 |
| `r_filmTint` | 0 |
| `r_filmSaturation` | 1 |
| `r_filmSharpen` | 0.3 |
| `r_filmVignette` | 0.3 |
| `r_filmGrain` | 0.2 |
| `r_filmGrainSize` | 1.5 |
| `r_filmAberration` | 0 |
| `r_dlightVolumetric` | 1 |
| `r_lensDirt` | 1 |
| `r_softBeams` | 1 |
| `r_beamLights` | 1 |
| `cg_lampInsects` | 1 |
| `r_caustics` | 1 |
| `cg_impactDebris` | 1 |
| `cg_drawSprites` | 0 |
| `cg_drawCrosshair` | 0 |
| `cg_teammateNames` | 0 |
| `cg_enemyCrosshairNames` | 0 |
| `cg_teammateCrosshairNames` | 0 |
| `cg_drawDemoHUD` | 0 |
| `r_enableBloom` | 0 |
