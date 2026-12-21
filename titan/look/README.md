# Look candidates for showcase-v2

Stills at 2560x1440 (`*_<candidate>.jpg`), 2x2 sheets `sheet_<frame>.jpg` (A | F / M | O), v1 for reference (`*_v1-reference.jpg`). Frames: the cold-open corridor before the impact (okremix demo 417.65, the earlier rocket's fireball still burning), mid-explosion (417.86), and the ts_ca1 arch (straight stone). Numbers: `metrics.json` (clipped = any channel >= 250 in the 8-bit output; luma = Rec.709 weights).

All four share the v2 work base (`tools/looks/showcase-v2-base.json`): natural players, r_dofStrength 0, r_filmGrain 0, r_lensDirt 0. They differ only in how highlights are handled.

| look | cold before impact: clipped / mean luma | explosion: clipped / mean | ts_ca1 arch: clipped / mean |
|---|---|---|---|
| v1 | 8.73 % / 94.7 | 11.34 % / 104.3 | 0.21 % / 18.6 |
| A-tamed | 6.89 % / 71.6 | 7.81 % / 77.8 | 0.00 % / 15.8 |
| F-white4x | 5.69 % / 76.7 | 6.28 % / 82.1 | 0.00 % / 18.6 |
| M-ob0-white4x | 3.55 % / 104.8 | 3.67 % / 107.9 | 0.00 % / 37.0 |
| O-ob0-white4x-contrast | 0.55 % / 77.7 | 0.85 % / 81.4 | 0.00 % / 24.0 |

## Candidates (cvars over the work base)

- **A-tamed** (effect lights and glows tamed): `r_lensFlareStrength 0.1 r_dlightVolumetricStrength 0.02 cg_lightFxPeak 1.0 cg_lightFxIntensity 0.7 r_ambientScale 1.5`
- **F-white4x** (A + tone map white point 4x): `r_lensFlareStrength 0.1 r_dlightVolumetricStrength 0.02 cg_lightFxPeak 1.0 cg_lightFxIntensity 0.7 r_ambientScale 1.5 r_forceToneMap 1 r_forceToneMapMin -8 r_forceToneMapAvg -1.1 r_forceToneMapMax 2`
- **M-ob0-white4x** (A + r_overBrightBits 0 + white point 4x): `r_lensFlareStrength 0.1 r_dlightVolumetricStrength 0.02 cg_lightFxPeak 1.0 cg_lightFxIntensity 0.7 r_ambientScale 1.5 r_overBrightBits 0 r_forceToneMap 1 r_forceToneMapMin -8 r_forceToneMapAvg -0.1 r_forceToneMapMax 2`
- **O-ob0-white4x-contrast** (M half a stop down + contrast 0.15 (chosen)): `r_lensFlareStrength 0.1 r_dlightVolumetricStrength 0.02 cg_lightFxPeak 1.0 cg_lightFxIntensity 0.7 r_ambientScale 1.5 r_overBrightBits 0 r_forceToneMap 1 r_forceToneMapMin -8 r_forceToneMapAvg -0.6 r_forceToneMapMax 2 r_filmContrast 0.15`

Also tried and dropped (stills in scout/look, numbers via tools/look_metrics.py): B (A at -1/3 stop: 3.8 % clipped but ts_ca1 too dark, luma 10.9), C (r_forceAutoExposure clamp -2..0: everything near black, the clamp works on -max..-min), D (B with TAA off: no visible gain in crispness, loses anti-aliasing in motion), E (white 2x), G (F with TAA off), H/I/J diagnostics (lights off, lights 0.35, white 8x: none changed clipping), K (no film/LUT: no change).

## Why the highlights clipped

QL's colour correction (tr_qlpost.c RB_ColorCorrect) multiplies the finished, tone-mapped image by 2 x r_overBrightBits (QL default 1). The tone map maps white to 1.0, so with r_overBrightBits 1 every value above 0.5 clipped: half of the filmic curve, the shoulder that keeps a fireball orange, was never seen, and no white point, exposure or light setting could fix it. r_overBrightBits 0 puts the map's overbright into the (float, r_hdr 1) lightmaps instead of a post multiply; the tone map then gets the whole curve. That is the change that matters; the rest is taste.

## Choice: O = showcase-v2

O keeps the explosion's colour (yellow core, orange body, smoke visible), clips 0.55 % / 0.85 % of the frame (v1: 8.73 % / 11.34 %) at about the same mean brightness as the tamed look, never clips a wall, and lifts the dark ts_ca1 stone (luma 24 vs 18.6) so the edges read. Textures: depth of field off and grain off removed the softness and speckle; r_picmip 0, trilinear and anisotropy 16 were already applied (read back); TAA stays on (sharpen 0.45) because the edge-chip flickers need still edges in motion.
