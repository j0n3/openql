# Showcase look: showcase-v2

Every capture uses **`showcase-v2`** (`/home/j0n3/showcase/tools/looks/showcase-v2.json`) unless its shot spec names another `look`. The rule: everything on, minus one. How it was chosen, with clipped-pixel and luminance numbers and the candidate stills: `look/README.md`.

The film's base look (2026-12-21, candidate O of review/look/). showcase-v1 (everything on) with: natural players (no forced model, skin, colours or outline); no global depth of field (r_dofStrength 0; shots with dc focus/rack set r_dofStrength in their base_cvars); no film grain; no lens dirt (chapter 08 only); tamed effect lights (cg_lightFxPeak 1, cg_lightFxIntensity 0.7), r_dlightVolumetricStrength 0.02, r_lensFlareStrength 0.1, r_ambientScale 1.5; and the highlight fix: r_overBrightBits 0, because QL's colour correction multiplies the finished image by 2 x r_overBrightBits after the tone map (tr_qlpost.c RB_ColorCorrect), so with 1 every tone-mapped value above 0.5 clipped and the filmic shoulder was thrown away; the map's overbright goes into the float lightmaps instead. With the full curve back: fixed tone map white point 4x (r_forceToneMap 1, Min -8, Avg -0.6, Max 2; auto exposure still adapts), r_filmContrast 0.15. Cold-open frame: 0.55 % clipped pixels (v1 8.73 %), explosion frame 0.85 % (v1 11.34 %), walls never clip.

Never on screen: `cg_draw2D 0` (HUD, crosshair, names, chat, centerprints, scoreboard), `cg_drawSprites 0` (chat balloon, medals, markers), `cg_drawCrosshair 0`, `cg_drawGun 0`, name cvars 0, `cg_drawDemoHUD 0`. Players are drawn with their own models, skins and team colours.

Depth of field: `r_dof 1` stays on (its shader is built at renderer start) with `r_dofStrength 0`; `r_effectsStatus` therefore prints `dof FAIL ... r_dofStrength is 0`, which is intended. Shots that use `dc focus` / `dc rack` set `r_dofStrength` (0.4-0.5) in their base_cvars.

## Latched (renderer start)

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
| `r_overBrightBits` | 0 |

## Live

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
| `r_dofStrength` | 0 |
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
| `r_ambientScale` | 1.5 |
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
| `cg_enemyOutline` | 0 |
| `r_filmLut` | natural |
| `r_filmLutStrength` | 1 |
| `r_filmLutPerMap` | 0 |
| `r_filmContrast` | 0.15 |
| `r_filmTint` | 0 |
| `r_filmSaturation` | 1 |
| `r_filmSharpen` | 0.3 |
| `r_filmVignette` | 0.3 |
| `r_filmGrain` | 0 |
| `r_filmGrainSize` | 1.5 |
| `r_filmAberration` | 0 |
| `r_dlightVolumetric` | 1 |
| `r_lensDirt` | 0 |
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
| `r_lensFlareStrength` | 0.1 |
| `r_dlightVolumetricStrength` | 0.02 |
| `cg_lightFxPeak` | 1.0 |
| `cg_lightFxIntensity` | 0.7 |
| `r_forceToneMap` | 1 |
| `r_forceToneMapMin` | -8 |
| `r_forceToneMapAvg` | -0.6 |
| `r_forceToneMapMax` | 2 |
