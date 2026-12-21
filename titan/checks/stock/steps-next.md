# Three-state steps on build-next (second unit, rough-v4)

|dY| luma at 1280x720. floor = subject-on take vs its launch-to-launch repeat (same build, com_seed 1). ratio = min subject mean / max floor mean. FLAG = ratio < 2.

| comparison | floor mean (max) | STOCK step mean | subject step | subject mean (min-max) | px>8 % | ratio | verdict |
|---|---|---|---|---|---|---|---|
| 03 r_softSprites (full frame) | 1.43 | 42.7-54.5 | r_softSprites 0->1 | 1.22-2.04 | 1.5-4.1 | 0.9x | FLAG |
| 03 r_softSprites (loupe region) | 1.66 | 43.0-86.3 | r_softSprites 0->1 | 3.32-4.01 | 6.7-7.6 | 2.0x | ok |
| 04 r_filmLut | 0.42 | 60.5-71.1 | no LUT -> bleach_bypass | 17.89-18.39 | 88.0-88.9 | 42.6x | ok |
| 04 r_filmLut | 0.42 | 60.5-71.1 | no LUT -> filmic | 4.27-4.44 | 10.3-10.5 | 10.2x | ok |
| 04 r_filmLut | 0.42 | 60.5-71.1 | no LUT -> golden | 2.37-2.72 | 0.9-3.5 | 5.6x | ok |
| 04 r_filmLut | 0.42 | 60.5-71.1 | no LUT -> gritty | 5.00-5.16 | 16.1-18.1 | 11.9x | ok |
| 04 r_filmLut | 0.42 | 60.5-71.1 | no LUT -> natural | 2.49-2.53 | 1.1-1.4 | 5.9x | ok |
| 04 r_filmLut | 0.42 | 60.5-71.1 | no LUT -> punchy | 11.72-12.01 | 71.6-73.1 | 27.9x | ok |
| 04 r_filmLut | 0.42 | 60.5-71.1 | no LUT -> quake | 5.23-5.56 | 20.5-22.9 | 12.5x | ok |
| 04 r_filmLut | 0.42 | 60.5-71.1 | no LUT -> steel | 7.58-8.06 | 44.5-50.5 | 18.0x | ok |
| 04 r_filmLut | 0.42 | 60.5-71.1 | no LUT -> teal_orange | 5.02-5.74 | 8.1-15.9 | 12.0x | ok |
| 05a cg_lightFx | 0.98 | 22.2-39.8 | cg_lightFx 0->1 | 0.14-6.03 | 0.0-19.1 | 0.1x | FLAG |
| 05c r_dlightVolumetric | 0.70 | 14.9-15.3 | volumetric 0<->1 (05c5 static toggle, frames 60.. vs 120..) | 5.48-5.50 | 24.0-24.1 | 7.8x | ok |
| 05c r_dlightVolumetric | 0.70 | 14.9-15.3 | same state, same take (05c5 frames 120.. vs 150..) | 5.20-5.41 | 22.5-23.6 | 7.4x | floor check |
| 06b cg_smoke | 2.45 | 57.1-61.7 | cg_smoke 0->1 | 2.66-3.78 | 9.1-12.6 | 1.1x | FLAG |
| 06b cg_smoke | 2.45 | 57.1-61.7 | cg_smoke 0->2 | 7.16-10.52 | 21.9-35.3 | 2.9x | ok |
| 06b cg_smoke | 2.45 | 57.1-61.7 | cg_smoke 1->2 | 7.00-9.62 | 19.7-28.9 | 2.9x | ok |
| 06c r_smokeTurbulence | 2.93 | 16.5-42.7 | r_smokeTurbulence 0->1 | 3.95-9.79 | 11.5-55.3 | 1.3x | FLAG |
| 07a r_ao | 0.42 | 16.1-20.7 | r_ao 0->2 | 5.47-5.88 | 21.8-26.5 | 13.0x | ok |
| 07d r_taa (full frame) | 1.64 | 28.5-48.0 | r_taa 0->1 | 1.35-1.55 | 0.5-1.0 | 0.8x | FLAG |
| 07d r_taa (loupe region) | 1.19 | 20.0-37.4 | r_taa 0->1 | 0.95-1.60 | 0.4-1.1 | 0.8x | FLAG |
| 07e r_ssgi | 2.07 | 42.4-43.2 | r_ssgi 0->1 | 8.09-8.49 | 27.5-28.0 | 3.9x | ok |
| 11b r_lava | 0.72 | 22.9-24.3 | r_lava 0->1 | 13.01-14.89 | 34.0-36.8 | 18.1x | ok |
| 11b r_lava | 0.72 | 22.9-24.3 | r_lava 0->3 | 12.74-14.90 | 34.6-37.5 | 17.7x | ok |
| 11c r_heatHaze | 0.72 | 26.9-27.7 | r_heatHaze 0->1 | 1.79-2.44 | 2.7-6.1 | 2.5x | ok |
| 11d r_caustics | 0.24 | 34.0-40.0 | r_caustics 0->1 | 3.01-3.53 | 5.3-7.2 | 12.5x | ok |

Flagged: 03 r_softSprites (full frame): r_softSprites 0->1; 05a cg_lightFx: cg_lightFx 0->1; 06b cg_smoke: cg_smoke 0->1; 06c r_smokeTurbulence: r_smokeTurbulence 0->1; 07d r_taa (full frame): r_taa 0->1; 07d r_taa (loupe region): r_taa 0->1

## Verdicts (per frame, subject_i / floor_i; second unit)

The automatic FLAG above compares the weakest subject frame with the worst floor frame. Read per frame:

- **03 r_softSprites:** full frame 0.9-2.0x (the fade is a small region). In the loupe region, where the comp points, it is 2.2 / 4.6 / 10x per frame. **ok**; the loupe carries the claim.
- **05a cg_lightFx:** frames 60 and 120 are before the rocket's light exists (subject = floor). With the light in frame (180/240/300): 7.3 / 4.9 / 5.3x. **ok**
- **05c r_dlightVolumetric:** the first table row used wrong frames (120 vs 150 straddles a toggle). Corrected on the 05c5 static toggle (toggles at frames ~81 / 141 / 201): 0 -> 1 mean 5.3-5.5, same-state 0.24-0.39, launch floor 0.70: 7.7x. **ok**
- **06b cg_smoke 0 -> 1:** 2.7 / 1.5 / 1.7 / 2.4x per frame. **FLAG (borderline)**: the "lit" cell is under 2x the floor on 2 of 4 frames. 0 -> 2 and 1 -> 2 are 2.9-10x. Still in the cut, as the grid's cell 3; director's call (relabel, say on screen, or drop the cell).
- **06c r_smokeTurbulence:** 3.2 / 6.6 / 6.4x at 1-3 s, but only 1.35x at 4.0 s, where the launch-to-launch floor itself jumps (11.9 % px > 8: smoke is not fully seed-deterministic late in the take). **Fixed in the cut:** the flicker now ends at 3.9 s (out 3.9), before that tail.
- **07d r_taa:** per-frame |dY| is below the floor (full frame 0.8-1.2x, loupe 0.8-1.6x); TAA's claim is temporal. Temporal crawl (mean frame-to-frame |dY| in the loupe region, 2.5-4.0 s, `taa-crawl-next.json`): taa0 4.12, taa1 3.86, repeat 3.88. The step is 0.26 against a floor of 0.018 (14.7x), so it is real but small: **6 % less shimmer**. **FLAG (claim size)**: the VO "Edges that stop crawling" overstates a 6 % drop. Still in the cut; director's call (soften the line, or cut 07d).
- **11b / 11c:** b27665d3 seed takes, floor = retribution still floor 0.72. 11c heat haze 2.5-3.4x. **ok**
- **STOCK steps:** 14.9-71 mean everywhere (21-49x the worst floor). **ok**
