# Cold open v4, layer by layer: results (second unit, 2026-12-22)

Director's brief (user-approved): a first-person entry on real lowest settings, slowing and leaving the eye in a pause mid-action, then STOCK, then a slow, reproducible orbit adding the OpenQL layers one by one. Two cuts from the same takes:
- a standalone showcase with full comparisons;
- a condensed film open.

## Cuts (reviewable on Titan)

| cut | EDL | master | proxy | length |
|---|---|---|---|---|
| standalone showcase | `/mnt/500ssd/showcase/edit/2u/00-cold-showcase-v4.json` | `overflow-2u/edit/00-cold/00-cold-showcase-rough-v4.mkv` | `review/2u/edit/00-cold-showcase-rough-v4.mp4` | 3:03 |
| film open (+ title) | `/mnt/500ssd/showcase/edit/2u/00-cold-v4.json` | `overflow-2u/edit/00-cold/00-cold-rough-v4.mkv` | `review/2u/edit/00-cold-rough-v4.mp4` | 38.8 s (open 32.3 s + title 6 s) |

**Standalone, in order:**
1. Entry on Lowest settings (7 s).
2. One 21 s segment per step: Lowest → STOCK, STOCK → OPENQL, #5, #6, #7, #12, #8, #4. Each segment has:
   - a label (name and what it adds);
   - three off/on alternations at 3 s per state, on the same orbit frames;
   - 3 s of difference map on the same frames (the gain is printed on screen).
3. The unfreeze (11.4 s): #13 off, then on, then its difference map, then a note on what isn't visible.

**Film:** entry (7 s), then one orbit with the layers cut in place, plus PR tags:
- LOWEST 0–1 s, STOCK 1–3, OPENQL 3–5;
- #5 5–7.5, #6 –9.5, #7 –11.5, #12 –14, #8 –16.5, #4 –20 (with the dolly zoom);
- then the full-frame heat (1.5 s), the unfreeze with #13 (3.4 s) and the title.

VO lines 00-01…05 are unchanged and placed at the freeze, STOCK, OPENQL, the full look and the heat.

**Length:** the orbit is 20 s, so the open is 32 s, not the ~45 s asked for. Re-shooting the orbit at 30 s would give each layer about 3 s in the film:
- 11 takes (lowest, STOCK, base, L2–L9 and a repeat), about 10 min of GPU and about 4 GB;
- then the measurements and comps again.

## Settings

**Lowest settings** (`tools/looks/lowest.json`, new):
- Base: the STOCK preset.
- Per the brief:
  - `r_picmip 10`;
  - `r_vertexLight 1` (no lightmaps);
  - `r_dynamicLight 0`;
  - `cg_shadows 0`.
- Low detail:
  - `r_lodBias 2` (the engine default −2 is the highest);
  - `r_detailtextures 0`;
  - `r_ext_max_anisotropy 0`;
  - `r_textureMode GL_LINEAR_MIPMAP_NEAREST` (bilinear);
  - `cg_simpleItems 1`.
- Already at their lowest by default: `r_normalMapping 0`, `r_specularMapping 0`, `r_ext_multisample 0`, `r_hdr 0`.
- `r_subdivisions` is read-only in this engine (curves keep 4).
- **No enhanced texture packs:**
  - the capture home holds only workshop map links;
  - the game dir holds only the fork's `pak01.pk3`, which is gore, menus and models, not textures;
  - the HD-01 texture pk3s are not installed in any capture home.

**STOCK** (`tools/looks/stock.json`): engine defaults with every default-on OpenQL cvar off. Same renderer (opengl2).

**OPENQL** (the 00b3 "base" take): look v3 with the 37 layer cvars off. What it adds over STOCK:
- HDR, tone mapping and auto exposure;
- 8× MSAA;
- sun and player shadows;
- normal, specular and cube maps;
- soft sprites;
- the film look (contrast, sharpen, vignette);
- depth haze.

**Layers** (cumulative, from the 00b3 spec):

| layer | cvars |
|---|---|
| #5 light and shadows | `cg_lightFx`, `cg_lightFxRailBeam`, `r_dlightShadows`, `r_dlightVolumetric` |
| #6 smoke | `cg_smoke`, `cg_muzzleSmoke`, `cg_shotSmoke`, `r_smokeTurbulence`, ambient particles, event FX |
| #7 AO, bounce light | `r_ao`, `r_contactShadows`, `r_taa`, `r_ssgi` |
| #12 blood, wet floor | `cg_gore`, `r_ssr`, `r_wetness` |
| #13 rocket, shockwave | `r_shockwave`, `cg_impactDebris` |
| #8 flare, dirt | `r_lensFlare`, `r_lensDirt`, `r_sunShafts`, `r_softBeams`, `r_beamLights`, `cg_lampInsects` |
| #9 edge chips | `r_edgeChip` |
| #4 grade | `r_filmLut` |

## Sources

- **Demo:** `steam/CA-j0n3-okremix-2025_05_16-19_27_28.dm_91`.
  - Spectating client 18 from 415.5 s.
  - He fires a rocket at 417.675; the freeze is at 417.74.
- **Orbit:** centre (−288, 2412, 810), yaw 300 → 100, radius 150 → 120, 17 s; then a 3 s dolly zoom.
- **Build and capture:** build-next (2358b389, the lava fix plus the edge-chip net fix), `com_seed 1`, `home-seed-clean`, 2560×1440 at 60 fps, nvenc-master.
- **Reused (main unit, read only):**
  - `overflow/takes/00-cold/00b3-orbit-layers-3s/{base, L1…L9}`;
  - `overflow/takes/00-cold/00b-orbit-ends-v2-stock3/stock`.
- **New (second unit), under `overflow-2u/takes/00-cold/`:**
  - `00f-entry-lowest` (`-next3`);
  - `00f-entry-stock` (`-next3`);
  - `00f-orbit-lowest`;
  - `00f-unfreeze` (L9 and no13);
  - repeats: `00b3 {base, L1, L9}-nextb` and `00f-unfreeze L9-nextb`.
- **Entry camera:**
  - The demo's own first person until the freeze, ramping 1 → 0.15× over the last 0.84 s.
  - The timescale goes back to 1 at the freeze, because the freeze clock runs at the timescale.
  - `dc key` path from the eye (`dc where 18` + 10) forward and up over the action, onto the orbit's start pose.
  - The path settles only as the freeze ends: frame 451 differs from orbit frame 0 by 3.5 mean |ΔY|, so the cut joins them with a 0.25 s dissolve.

## Repeatability and noise floor (TAA history included)

All on the same orbit frames: every 60th, plus 0–50 every 10.
- **Floors (launch-to-launch repeat):**
  - Without TAA (base, L1): **0.0**. The frozen orbit renders bit-identically.
  - Full look (L9, TAA on): **0.9–2.0, steady from frame 0**.
- **TAA history:** there is no start-up transient. The 1 s preroll fully settles it, so every frame is comparable.
- **Unfreeze floor:** 0.4–1.5.
- **Visibility rule:** a step counts as visible on a frame when it is at least 2× the TAA floor there.

## Steps (mean |ΔY|, luma 1280×720)

| step | mean | frames ≥ 2× floor | verdict |
|---|---|---|---|
| Lowest → STOCK | 51–75 | 25/25 | visible |
| STOCK → OPENQL | 34–72 | 25/25 | visible |
| #11 lava (base → L1) | 0.0–1.1, 0 % px > 8 | 0/25 | **not in frame, left out** |
| #5 light and shadows | 13.3–26.4 | 25/25 (floor 0) | visible |
| #6 smoke | 7.6–11.4 | 25/25 (floor 0) | visible |
| #7 AO, bounce light (+TAA) | 2.6–6.0 | 24/25 | visible |
| #12 blood, wet floor | 1.3–7.7 | 16/25 (from orbit 4 s on) | visible; its alternations start at 2 s |
| #13 rocket, shockwave (orbit) | 1.0–2.6 | 1/25 | not visible while frozen |
| #13 rocket, shockwave (unfreeze) | 1.3–11.0 | 5–18× during the blast (0.3–1.7 s) | **visible in the unfreeze** |
| #8 flare, dirt | 1.3–3.5 | 13/25 (median 2.0×) | **borderline**: best at orbit 0–6 s and 13–18 s |
| #9 edge chips | 0.9–2.1 | 0/25 | **not visible in this shot, left out** |
| #4 grade | 2.4–3.2 | 17/25 (median 2.2×) | visible, small |

- **Pairs used for #8 and #4:** L6 → L7 and L8 → L9. L6 and L8 match L5 and L7 to within the floor, so the visible chain stays continuous.
- **Difference-map gains:**

| step | gain |
|---|---|
| Lowest → STOCK, STOCK → OPENQL, #5 | ×1 |
| #6, #13 | ×2 |
| #7, #12 | ×4 |
| #8, #4 | ×6 |

Data:
- `cold-v4-steps.json` (orbit);
- `cold-v4-unfreeze-13.json` (unfreeze);
- tools: `overflow-2u/tools/cold_measure.py`, `cold_comp.py`, `cold_edl.py`.
