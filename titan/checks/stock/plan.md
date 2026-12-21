# Three-state comparisons (option B): plan, no shooting yet

Second unit, 2026-12-21. The inventory with film times is in `inventory.md`. The STOCK preset is `stock-look.json`, with its checks in this folder. Clip lengths assume today's lengths plus about 1 s per added state, until the user sends clip-length instructions.

## Shared rules for the round

- **Build:** one seed build for every new take: seed b27665d3 + 1f366a0, which is origin/fork-build 5dfa161 (b92d2f24 + the lava fix) plus com_seed. The main unit's `build-lavaswirl` (3e5b7943) is exactly that. Everyone uses `com_seed 1` and `home-seed-clean` (or `home-clean`).
- **Reusing existing takes:**
  - The lava fix only changes `lava_fp.glsl`. Existing takes on b27665d3 with seed can therefore be paired with a new STOCK take wherever no okremix lava is in frame.
  - Shots with okremix lava in frame need every state re-shot on the new build.
  - The main unit reported retribution as visually unchanged. **To do before the round:** confirm it with a ΔY still pair (b27665d3 vs 3e5b7943, 1 still each, a few minutes).
  - Takes on b92d2f24 without a seed cannot be matched, so all their states are re-shot.
- **STOCK preset:** `stock-look.json` contains engine defaults, plus the 18 default-on fork cvars switched off, plus the no-HUD/no-names capture settings. `tools/looks/` belongs to the main unit, so it needs to copy the file to `tools/looks/stock.json` (my specs can use `look: null` with the same cvars meanwhile).
  - `r_effectsStatus` on it: 1 on, 32 off, 0 FAIL. The 1 on is `r_postProcess`, which is the opengl2 scene target and not an OpenQL effect.
  - All 268 fork cvars were dumped live: 18 set off, 110 off at their default, 129 inert parameters, 11 capture tooling (`fork-cvars-stock.tsv`).
- **States and pills:** `STOCK` (grey) → `OPENQL` (white, look v3 with the subject off) → `OPENQL + <cvar>` (lime). STOCK always comes first.
- **Tooling the main unit owns:** `comp/showcomp.py` needs these additions:
  - a 3-state flicker (A → B → C cycle, with a tag per state);
  - a grey STOCK pill style;
  - a two-step wipe (two lines) or a 3-way split device;
  - grid cell labels in the three colours.
  
  Nothing can be comped in the new format until those exist. I can write them if the main unit prefers, but not without its OK.
- **Honesty:**
  - **STOCK vs OPENQL (subject off):** measured at all five film locations, mean |ΔY| is 25–35 with 76–87 % of pixels over 8 (`stock-vs-v3-dY.json`, full look v3 vs STOCK). The subject-off step differs from v3 only by the subject, so STOCK vs OPENQL clears the floor (about 1.3) by a wide margin everywhere. It is not identical anywhere, AO included: STOCK has no HDR, no tone map, no haze, no MSAA and no grade.
  - **The real risk is the opposite.** Next to the big STOCK step, a small subject step can look negligible. Examples: AO, TAA and r_softSprites (03a measured ΔY 10.7, but only in a floor crop). Every subject step gets measured again on the new takes, and any step under 2× floor gets said on screen or cut.
  - **Heat and debug views stay 2-state** (OPENQL → OPENQL + cvar). A STOCK heat would light up the whole frame at ΔY 25–35 and say nothing about the subject. Your call: I recommend keeping them subject-only, with the pill reading `OPENQL → OPENQL + <cvar>`.

## One row per comparison

Takes = captures needed (one variant = one take, about 1–2 min of GPU each). "STOCK only" means the existing OPENQL off/on takes are seed-matched and reusable.

| # | film t (v1) | ch | shot | now | new treatment | takes needed | cost | who |
|---|---|---|---|---|---|---|---|---|
| 1 | 0:05–0:25 | 00 | 00b/00c layers | L0 partial stock → L1…L9 (v2, no seed) | L0 becomes true **STOCK**. Add L0b **OPENQL** (v3 with every layer off). The layers then build on v3. | STOCK, OPENQL-base, L1…L9 (look v3); lava in frame | 11 | main |
| 2 | 0:00–0:05 | 00 | 00a approach | stock-ish approach (v2 L0) | approach in true STOCK | STOCK | 1 | main |
| 3 | 0:25.2 | 00 | 00d heat | L0 vs L9 | STOCK vs full (the cold open's point is the whole look, so the heat stays) | reuses #1 | 0 | main |
| 4 | 1:47.6 | 03 | 03a2 zoom (live toggle) | r_softSprites 0/1 | 3-state pill: STOCK segment cut in from a STOCK take, then the toggle | STOCK + toggle (okremix lava in frame) | 2 | 2u |
| 5 | 1:52.3 | 03 | 03b loupe | 0/1 | 3-state loupe | reuses #4 | 0 | 2u |
| 6 | 2:02.3 | 04 | 04a LUT grid 3×3 | 9 LUTs | **4×3 grid**: STOCK, OPENQL (no LUT), 10 LUTs | STOCK + no-LUT, + 10 LUT re-takes if lava is in frame (to check) | 2 (12) | 2u |
| 7 | 2:35–2:43 | 05 | 05a4 hook + flicker | cg_lightFx 0/1, v2, no seed | 3-state flicker on look v3 | STOCK, off, on | 3 | 2u |
| 8 | 2:43.7 | 05 | 05c4 volumetric ramp | 0 → 0.07 | 1 s STOCK segment, then the ramp | STOCK (hiddenfortress, no lava) | 1 | 2u |
| 9 | 3:02.3 | 06 | 06b3 grid 2×2 | s0/s1/s2 + legend | **2×2**: STOCK, cg_smoke 0, 1, 2 (the legend moves into the cell labels) | STOCK, + s0–s2 if lava is in frame (to check) | 1 (4) | 2u |
| 10 | 3:07.5 | 06 | 06c turbulence flicker | 0/1 | 3-state flicker | STOCK | 1 | 2u |
| 11 | 3:24.6 | 07 | 07a2 AO flicker | off/on | 3-state flicker (see the honesty note) | STOCK | 1 | 2u |
| 12 | 3:37.4 | 07 | 07d TAA loupe | 0/1 | 3-state loupe (STOCK also has no MSAA: honest, and more jagged) | STOCK | 1 | 2u |
| 13 | 3:40.0 | 07 | 07e SSGI flicker | 0/1 (lava-fix takes) | 3-state flicker | STOCK on 3e5b7943 | 1 | 2u |
| 14 | 3:53.1 | 08 | 08a sunshafts (live) | 0 → 1 | 3-state pill | STOCK + toggle re-take (no seed now) | 2 | main |
| 15 | 4:00.8 | 08 | 08b3 soft beams (live) | 0 → 1 → 3 | STOCK first, then the toggle | STOCK + toggle | 2 | main |
| 16 | 4:08.8 | 08 | 08c lens (live) | 0 → 1 | 3-state pill | STOCK + toggle | 2 | main |
| 17 | 4:13.9 | 08 | 08d3 insects loupe (live) | 0 → 1 | 3-state loupe | STOCK + toggle | 2 | main |
| 18 | 4:26–4:34 | 09 | 09b2 hook + flicker | r_edgeChip 0/1, v2, no seed | 3-state flicker, v3 | STOCK, off, on | 3 | main |
| 19 | 4:38.0 | 09 | 09c2 wipe | 0/1 | two-step wipe STOCK │ OPENQL │ +r_edgeChip | STOCK, off, on | 3 | main |
| 20 | 4:43–4:45 | 09 | 09d4 zoom + loupe | 0/1 | 3-state loupe | STOCK, off, on | 3 | main |
| 21 | 4:59.8 | 09 | 09g2 grid 1×3 | chip 1/2/depth 3 | **3×2**: STOCK, OPENQL (chip 0), chip 1, chip 2, depth 3, plus a label/cost cell | 5 takes (no seed now) | 5 | main |
| 22 | 5:54.9 | 11 | 11b2 lava grid 1×3 | r_lava 0/1/3 | **2×2**: STOCK, r_lava 0, 1, 3 | STOCK (if retribution is confirmed unchanged), else 4 | 1 (4) | 2u |
| 23 | 6:03.5 | 11 | 11c heat-haze flicker | 0/1 | 3-state flicker | STOCK (same condition) | 1 (3) | 2u |
| 24 | 6:10.9 | 11 | 11d2 caustics flicker | 0/1, v2, no seed | 3-state flicker, v3 | STOCK, off, on (dredwerkz) | 3 | 2u |
| 25 | 6:35.3 | 12 | 12b2 SSR flicker (live) | 0/1 | 3-state flicker | STOCK + toggle (okremix lava, to check) | 2 | main |
| 26 | 6:48.5 | 13 | 13a rails grid | styles 1–6 | **4×2**: STOCK + 6 styles + label cell (style 1 = OPENQL classic) | STOCK + 6 re-takes (no seed now) | 7 | main |
| 27 | ~6:52 | 13 | 13b2 LG catalogue (live) | styles 1–21 | STOCK segment first, then the catalogue | STOCK + ride re-take | 2 | main |
| 28 | 6:59.1 | 13 | 13c1 plasma pills (live) | styles 1–7 | STOCK segment first | STOCK + toggle | 2 | main |
| 29 | 7:04.8 | 13 | 13c2 gauntlet pills (live) | styles | STOCK segment first | STOCK + toggle | 2 | main |
| 30 | 7:08.9 | 13 | 13d3 debris flicker | 0/1 (seed) | 3-state flicker | STOCK | 1 | main |
| 31 | 7:13.7 | 13 | 13e shockwave split | 0/1 | 3-way split | STOCK, off, on | 3 | main |

**Kept as they are (proposal, your call):**
- **Heat and debug views** (00d is handled in #3; 03b debug, 06c, 07a2, 07e, 08b3, 09b2, 11c3 and 11d2 heats): they stay subject-only, as argued above. If the lava check forces a re-shot pair, the matching heat is rebuilt from the new takes at no extra capture cost.
- **Tool comparisons** (02a seek split, 02b shutter grid, 10a console, 10b moves grid, 14a split, 14c pip): no render effect is being compared, so a STOCK state means nothing there.
- **14b exposure per view:** this is a before/after of a fix. STOCK has no auto exposure at all, so a third state would not show the subject.
- **11e bubbles, 12a2 freeze, 12c time-lapse:** single-state showcases, not comparisons. A 1 s STOCK cut-in is possible (+1 take each) if you want them too.
- **Finale F2:** it compares DEFAULTS │ ON, and the VO line is "Almost every effect you saw is off by default." DEFAULTS keeps the default-on fork features (soft sprites and the rest), so it is not STOCK. That is correct for the claim it makes. Options:
  - (a) keep it as it is (recommended);
  - (b) make it a two-step wipe STOCK │ DEFAULTS │ ON (2 takes plus a VO tweak).

## Cost

| owner | comparisons | takes (best case) | takes (if lava forces re-takes) |
|---|---|---|---|
| second unit (03, 04, 05, 06, 07, 11, finale) | 13 (#4–13, #22–24) | 18 | 36 |
| main unit (00, 08, 09, 12, 13) | 18 (#1–3, #14–21, #25–31) | 53 | 53 |

GPU time for captures is small: about 1–2 min per take, so 71–89 takes come to roughly 1.5–3 h for both units, renders one at a time behind the GPU lock. The bigger costs:
- the showcomp devices (3-state flicker, two-step wipe, STOCK pill), which come first;
- re-comping 31 comparisons;
- re-cutting 10 chapters.

Assuming today's lengths plus 1 s per added state, the film grows by about 30 s.

Disk: the SSD has 15 GB free. Second-unit takes stage on /home overflow, at about 0.3 GB per master take and 1–2 GB per lossless take.

## Open questions for you and the user

1. Should heat and debug views stay subject-only? (My recommendation: yes.)
2. Is the finale (a) or (b)?
3. Should the cold open's layer build start at STOCK and pass through an OPENQL base frame before the PR layers? (#1 assumes yes.)
4. Which unit writes the showcomp devices?
5. Can the 1 s per added state be cut back where the stock step is obvious (lava, grade)?
