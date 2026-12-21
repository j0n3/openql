# OpenQL — "One Frame at a Time"
Technical showcase · 2560×1440 · 60 fps · English · ~12–14 min

## The idea in one line
We take a single moment of a Quake match apart, layer by layer, and put it back
together: each layer is one pull request. The film is a tour of the engine
told by two synthetic broadcast commentators, one who explains and one
who keeps interrupting.

## Voices
Qwen3-TTS 1.7B CustomVoice, local on Corvus, the broadcaster's own speakers:
- **Aiden** — narrator (the analyst): calm, precise, numbers.
- **Ryan** — co-host (play-by-play): impatient, funny, says what the viewer thinks
  ("I can't see the difference." / "Do it again.").
  These are the off-script moments: short, never more than one per chapter, and they always
  lead into the next piece of evidence.
- Both come from the broadcaster's own synthetic voices: the same commentators
  that call live matches. They know it, and can joke about it once.

## Visual language (the same everywhere, so it is easy to follow)
| Device | What it is | When |
|---|---|---|
| **Flicker** | the same shot, effect ON/OFF every 0.8 s, 3–4 times, with an `ON`/`OFF` tag | every effect, first look |
| **Wipe** | a lime divider crossing the frame: left OFF, right ON | the hero comparison |
| **Heat** | where the pixels changed: difference of ON vs OFF, amplified and coloured (dark → lime → white) over a grey copy of the frame | subtle effects: AO, TAA, SSGI, exposure, LUT, lens dirt |
| **Sweep** | a cvar ramped live with `dc ramp`, its value ticking in a pill at the corner | effects with a strength |
| **Grid** | 2×2 or 3×3 of the same frame at different values | LUT presets, styles (rail, plasma, lightning) |
| **Loupe** | a circular zoom on a detail, 3–4× | edge chips, TAA, sprites, parallax |
| **Bullet time** | `dc freeze`: the world stops, the camera keeps flying | smoke, lights, gore, shockwave |
| **Cvar pill** | `r_edgeChip 1` in Barlow Bold on black, lime `#c0ff21` value, bottom left, appears the instant a value changes | always |

Every number on screen is real: cvar names and values come from the shot list that
drives the capture, not typed by hand.

## Chapter template (30–60 s each)
1. **Card** (3 s): PR number and title, `+lines / files`, depends on #x #y, the cvars.
2. **Hook** (3–5 s): the best shot, no explanation.
3. **What it does** (10–20 s): narrator over Flicker/Wipe.
4. **Proof for the hard-to-see parts** (5–15 s): Heat, Loupe or Sweep.
5. **Off-script line** (≤ 5 s), optional.
6. **Footer** (2 s): cost in ms/frame (Titan RTX, 1440p), default state, latched or live.

Every card is a chapter marker: the PR description links to `?t=<second>`.

## Structure
| Time | Section |
|---|---|
| 0:00 | **Cold open: "Everything off."** A frozen rocket hit. The camera orbits. Fourteen layers switch on one by one, each with its PR number flying in. Ends on the full frame. |
| 0:40 | **Title.** OPENQL wordmark, "14 pull requests · ~82,000 lines of code · one frame at a time". |
| 0:50 | **The map.** The 14 PRs as a metro map of dependencies; it returns between waves and lights up as we go. |
| 1:00 | **Wave 1 — Foundations** (#1–#4), brisk. |
| 3:30 | **Wave 2 — Light and matter** (#5–#10). |
| 8:00 | **Wave 3 — Built on top** (#11–#14). |
| 12:00 | **Finale: everything off ↔ everything on**, Wipe across the best moment of the best demo, at full speed then in bullet time. |
| 12:40 | **End card.** |

## Production pipeline
1. **Shot list** (`shots.yaml`): demo, time range, director cameras (`dc …`),
   cvar sets A/B, ramps, freeze points. This is the single source of truth.
2. **Capture** (Titan, NVIDIA): one pass per variant, through the engine's own
   video capture at 2560×1440, 60 fps, near-lossless. Demos replay
   identically, so A and B line up frame by frame (only random particles differ, and
   they are the effect).
3. **Compositing** (ffmpeg filter graphs, generated from the shot list):
   Flicker, Wipe, Heat, Grid, Loupe, pills.
4. **Graphics**: cards, the metro map and the title, rendered from HTML templates:
   OpenQL wordmark (`content/pak01/gfx/openql/overtake.svg`), lime `#c0ff21`,
   off-white `#f6f7fa`, near-black, Barlow Regular/Bold.
5. **Voice**: script lines through the broadcaster's TTS, one file per line, timed to the
   edit.
6. **Edit**: an edit decision list assembles the cut, mixes voice and game sound, and writes
   the chapter list (the PR timestamps) automatically.
7. **Review**: I look at every rendered shot (frames sampled) before it goes into
   the cut.

## Who does what
- **Director/writer** (me): script, shot list, camera work, review of every shot,
  the cut.
- **Small agents** (cheaper models): finding frag moments in demos, inventories,
  writing the compositing functions, rendering cards, batch captures, TTS.
- **Titan**: capture farm (1440p, heavy effects). **Corvus**: compositing, review
  and the macOS cost numbers.

## Plan
1. **Pilot**: cold open + one full chapter, to lock the look. You approve.
2. **Wave 2** (the spectacular part), then waves 3 and 1.
3. **Finale, title, metro map, end card**, final mix.
4. Later, separately: cut the PRs, test each with what it depends on, link each
   PR to its second in the video.

---

# The chapters

Sizes are estimates from the current `fork-build` diff (code lines added,
LUT data and generated assets apart). They become exact when each PR is cut.
"Live" means the cvar changes on the spot (it can be ramped or flickered within
one capture); "latched" needs `vid_restart`, so A and B are two captures.

## Cold open — "Everything off" (0:00–0:40)
- **Shot**: a rocket hits a player in a dark corridor next to a lava pool
  (best moment from the demo hunt). `dc freeze` at impact, 20 s; `dc orbit`
  around the explosion, 180°, slow ease.
- **Build-up**: the frame starts as stock OpenQL. Every ~2 s one layer switches on
  with a "thump" and its PR number flies to the corner: #11 lava → #5 lights and
  shadows → #6 smoke → #7 AO and SSGI → #12 blood and wet floor → #13 rocket
  style and shockwave → #8 lens flare and dirt → #9 edge chips → #4 grade.
- **VO** (Aiden): "This is one frame of Quake. Twenty-seven years old. Let's
  take it apart."  *(beat)*  Ryan: "Or put it back together."  Aiden: "That too."
- Then, the whole frame in Heat for one second: everything that changed, glowing.

## Title (0:40–0:50)
OPENQL wordmark assembles from chipped-stone fragments (the look of #9). "14 pull requests · ~82,000 lines · one frame at a time."

## The map (0:50–1:00)
The 14 PRs as stations on a metro map, three lines (waves), dependency
arrows. VO: "Fourteen pull requests. Each one stands alone, or says exactly
what it stands on."

## Wave 1 — Foundations

### #1 Fixes and renderer housekeeping (~20 s) · deps: none
- Not visual: done as a **speed-run**. A countdown "5 fixes · 15 s".
  Each fix is one card + one 2 s clip: shotgun puff now starts at the barrel
  (Flicker); the water surface drawn once (Heat shows the double pass gone);
  the texture unit table (a scrolling code shot of `tr_texunits.h`, checked at
  compile time).
- Ryan (off-script): "That's it? Fixes get fifteen seconds?"  Aiden: "Fixes
  get merged. Effects get explained."

### #2 Demo and video tools (~45 s) · deps: none · cvars: `cl_demoFastSeek`, `cl_aviMotionBlur`, `cl_aviShutter`, `cl_aviShutterWindow`, `cl_videoFrameRate`
- **Seek**: split screen. Left `cl_demoFastSeek 0`, right `1`, both jump to
  minute 9 of a long demo; on-screen stopwatches. Right lands, left keeps walking.
- **Motion blur**: a rail sweep at 60 fps: Grid of shutter 0 / 90 / 180 / 360.
  Then a rocket flyby in slow motion with `cl_aviMotionBlur 16`.
- Ryan: "So everything in this video..."  Aiden: "...was captured with this PR."
  Ryan: "Including me?"  Aiden: "You were recorded separately. Thankfully."

### #3 Sprites and HD materials (~35 s) · `r_softSprites` (latched on), `r_softSpritesScale`, `r_parallaxGrazing` (latched)
- Explosion against a floor–wall corner: the hard line where the sprite cuts
  the wall vs the soft fade (Flicker + Loupe). `r_softSprites 2` debug view
  for one second: red/green where it fades.
- Parallax floor at a grazing angle, camera `dc move` low over the floor:
  smearing vs clean (Wipe).

### #4 Colour grading (~30 s) · `r_filmLut`, `r_filmLutStrength` (live)
- One frozen frame, **Grid 3×3** of the presets, then the camera picks one,
  the grid collapses into it and `r_filmLutStrength` sweeps 0 → 1.
- Card fact: "359,000 of the lines are colour tables. The code is 749."
- Ryan: "Most of this PR is numbers."  Aiden: "Most of every PR is numbers.
  These are just honest about it."

## Wave 2 — Light and matter

### #5 Effect lights, light shadows, volumetric light (~60 s) · `cg_lightFx`, `r_dlightShadows` (latched), `r_dlightVolumetric`, `r_dlightVolumetricStrength` (live), `cg_occludedFx`, `r_dlightModelMax`
- Rocket fired down a dark corridor with a pillar. Flicker of `cg_lightFx`:
  the flash now has a temperature (white → orange → red).
- Shadows: the pillar's shadow sweeps the wall as the rocket passes (Wipe vs
  stock, where the wall just brightens).
- Volumetric: `dc freeze` mid-flight; Sweep of `r_dlightVolumetricStrength`
  0 → 0.1 while the camera orbits: with shadows on, the glow turns into shafts.
- `r_dlightModelMax`: Loupe on a gun next to its own muzzle flash: burnt
  white → glowing.
- Ryan: "It's a light. It moves."  Aiden: "Four of them, each with its own
  shadows, every frame. The bill is in the corner."  (footer: the measured cost)

### #6 Particles and smoke (~60 s) · `cg_smoke 1/2`, `r_smokeTurbulence`, `cg_muzzleSmoke`, `cg_ambientParticles`, `cg_eventFx*`
- Rocket trails in bullet time, camera flying *through* the volumetric smoke.
- `cg_smoke` Grid: off / 1 lit / 2 volumetric.
- Turbulence: a player runs through an old trail; the trail tears into eddies
  (Flicker of `r_smokeTurbulence`).
- Ambient: embers over lava, dust in a light beam, fish (yes) in water.
- Ryan: "Fish."  Aiden: "Fish."

### #7 Screen space: AO, contact shadows, TAA, indirect light (~60 s) · `r_ao`, `r_contactShadows` (latched), `r_taa`, `r_taaSharpen`, `r_ssgi` (latched)
- The subtle chapter, so it is built around **Heat**.
- AO: a stairwell and a player on the floor. Flicker ×3, then Heat: corners
  and feet light up. Then `r_aoDebug 1`: the AO buffer alone.
- TAA: thin railings and wires, Loupe 4×: jaggies crawling vs still.
- SSGI: lava next to a grey wall; Flicker: the wall turns red; Heat confirms.
- Ryan: "I genuinely can't see it."  Aiden: "Then look here." → Heat.

### #8 Map lights (~50 s) · `r_sunShafts`, `r_lensFlare` (latched), `r_lensDirt` (latched), `r_softBeams`, `r_beamLights`, `cg_lampInsects`
- Sun shafts: outdoor map, camera turns towards the sun through a gap.
- Soft beams: a lamp cone meeting a floor; hard cut line vs soft fade
  (`r_softBeams 3` debug for a second).
- Lens flare + dirt: an explosion close to camera, Flicker.
- Insects: a slow push-in to a lamp. Ryan: "Somebody modelled moths."
  Aiden: "Somebody modelled moths."

### #9 Edge chips — PILOT, fully written below (~60 s)

### #10 Demo camera director (~45 s) · `dc` (26 subcommands)
- Meta chapter: we show the **shot list** of a shot we already saw, then the
  same shot built live: `dc key` spline drawn, `dc orbit`, `dc vertigo`
  (dolly zoom on a frag), `dc rack` focus pull between two players, `dc freeze`.
- Split: left the command typed, right the camera doing it.
- Ryan: "Every shot in this video..."  Aiden: "...was directed with this.
  By the same writer as this line."

## Wave 3 — Built on top

### #11 Lava and water (~60 s) · `r_lava 1–3`, `r_lavaGlow`, `cg_lavaBubbles`, `r_heatHaze`, `r_caustics` · deps: #5 #6
- Low dolly across a lava pool: Grid of `r_lava` 0/1/2/3, then full screen at 3:
  crust plates, cracks, bubbles bursting with light.
- Heat haze: the far wall wobbling above the lava, gone higher up (Flicker).
- Caustics: underwater, looking up then down at the pool floor.

### #12 Blood, reflections and wet floors (~50 s) · `cg_gore`, `cg_goreQuality`, `r_ssr`, `r_wetness` (latched) · deps: #5 #6
- Rail kill on a polished floor, bullet time, the camera low: liquid blood,
  then the pool reflecting the room (`r_ssr` Flicker), drying over time
  (time-lapse at 8×).
- Card note: "Off by default. Blood in live games stays off unless you ask."
- Ryan: "Viewer discretion."  Aiden: "Physics discretion."

### #13 Weapons (~60 s) · `cg_railStyle 1–6`, `cg_lightningStyle 1–21`, `cg_plasmaStyle 1–7`, `cg_gauntletStyle 0–3`, `cg_impactDebris`, `r_shockwave` · deps: #3 #5 #6
- **Grids** are the stars here: 6 rail styles firing at the same wall at the
  same frame; 21 lightning styles as a fast-cut "catalogue" with names.
- Impact debris: a rocket into a stone wall in bullet time.
- Shockwave: close rocket, the view bending in a ring (Flicker).
- Ryan: "Twenty-one lightning guns."  Aiden: "Twenty-one styles. One gun."

### #14 Local spectator views and per-camera exposure (~45 s) · `broadcast split|pip|wipe`, `r_autoExposure` · deps: #10
- A live split between two players, one in a bright atrium, one in a dark
  corridor: before, the bright one darkens the other; after, each camera
  keeps its own exposure.
- The `broadcast wipe` transition used *as* the transition into the finale.

## Finale (12:00–12:40)
- Best moment of the best demo at full speed, everything on.
- Then the same moment, Wipe everything off ↔ on, and bullet time orbit.
- VO: Aiden: "Every effect you saw is off by default. Every one is a cvar.
  Every one costs a number you saw on screen."  Ryan: "And every one is
  ridiculous."  Aiden: "That's not a technical term."

## End card
OPENQL wordmark · "Fourteen pull requests" · repository URL.
*(Option to discuss: one line saying the film was scripted, directed, captured,
edited and voiced by an AI system. Only if you want it.)*

---

# Pilot chapter, shot by shot — #9 Edge chips (60 s)

**Facts for the card**: `+9,477 lines · 1 file` (`tr_edgechip.c`, plus small hooks) ·
deps: none · `r_edgeChip 0/1/2` (latched), `r_edgeChipDepth` (latched),
`r_edgeChipCurves` (latched), `r_edgeChipDistance` (live) · verified on 171
maps, 0 holes · off by default.

| t | Picture | Device | Sound / VO |
|---|---|---|---|
| 0:00 | **Card**. The text chips off as it appears. | card | low hit |
| 0:03 | **Hook**: a slow `dc move` along a stone ledge at eye level, low sun: the edge is broken, uneven, catching light. No UI. | — | ambient |
| 0:07 | The same move, **Flicker** ON/OFF ×4: knife-straight edge ↔ broken edge. | Flicker + pill `r_edgeChip 0 ↔ 1` | Aiden: "Quake's world is made of perfect boxes. Real stone isn't." |
| 0:13 | Silhouette shot: a pillar edge against the sky, `dc orbit` 30°. **Wipe** left→right. | Wipe | Aiden: "Edge chips break the corners of the map — real geometry, not a texture trick. The silhouette changes. The collision doesn't." |
| 0:22 | **Loupe** 4× on a corner where three blocks meet: the joints between chipped stretches. | Loupe | Aiden: "Where two blocks meet, the chips have to agree. Where a curve meets a block, too." |
| 0:28 | **X-ray**: debug view, chip mesh in lime wireframe over the map, `dc orbit` around a column. | debug view | Ryan: "How many lines did this take?" |
| 0:33 | Big number on screen: **9,477**. | card | Aiden: "Nine thousand, four hundred and seventy-seven." Ryan: "To break things." Aiden: "On purpose." |
| 0:37 | **Grid 1×3**: `r_edgeChip 1` / `2` / `r_edgeChipDepth 3`. | Grid | Aiden: "Two levels, and a depth." |
| 0:43 | **The sweep**: fast montage of 12 maps, 0.5 s each, a counter ticking `0 holes` up to `171 maps`. | montage + counter | Aiden: "Tested on one hundred and seventy-one maps. Zero holes." |
| 0:52 | Cost footer: `≈0.6 ms/frame (Mac; Titan figure to measure) · built at map load · off by default`. | footer | — |
| 0:55 | Transition: the frame chips apart into the next card. | transition | hit |

**What I need to capture it**: 6 shots on courtyard / ts_ca1 / blackcathedral
(maps already used for the sweep), 2–4 captures each (latched), plus the
montage taken from the sweep's own camera list.

---

# Demos

What we have is thin: two ra3map1 CA demos, a 16.7 MB deepinside CA match,
a few short FFA takes and effect-test demos (water, lava, dredwerkz,
hiddenfortress, cliffside, campgrounds). Plan:
1. A small agent scans the broadcaster's recordings on Titan and every local
   demo with the demo index: frags, rockets near lava, rails in dark rooms,
   mid-airs, gibs, water.
2. **A "studio session" (your part, ~30 min)**: you play a bot match on a short list of maps
   while following a shot list of actions ("fire rockets down
   this corridor", "die in this lava", "rail someone on this polished floor").
   Staged demos give the best shots, and most chapters need one specific moment.
