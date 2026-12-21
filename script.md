# "One Frame at a Time" — shooting script v1

Companion to `treatment.md` (concept, devices) and `production.md` (plumbing).
Maps and exact cameras get filled in after scouting (`shots/`); this script fixes
the story, the camera language and every spoken line.

## Direction rules
1. **Everything on, minus one.** The base look of every chapter is the full
   OpenQL look (all effects on, tuned). A comparison toggles only the cvars of
   the PR on screen, so the viewer sees what that PR adds to the final picture.
   If another effect hides it (smoke over AO, grade over SSGI), that effect is
   lowered for the shot and the card says so.
2. **The camera is a broadcast crew, not a tripod.**
   - *Drone*: `dc key` splines, long and smooth, low over the floor, through
     doorways, rising over walls. Every chapter is entered by a drone flight
     from where the last one ended.
   - *TV zoom*: `dc zoom` snaps (fov 90 → 35 in 8–10 frames, ease out) with
     `dc shake 0.4 1.5` for 1 s, as an operator finding the action. Used to
     "notice" a detail before the Loupe.
   - *Focus*: `dc rack` from a player to the detail being explained (depth of
     field), never more than once per chapter.
   - *Dolly zoom*: `dc vertigo` only for the three big reveals (cold open, lava,
     finale).
   - *Slow motion*: 0.25 for action, `dc freeze` for bullet time; real speed
     only for the montages.
   - *Dutch*: `dc roll` 6–10° on the off-script beats, back to level after.
3. **One idea per shot.** No shot longer than 6 s unless it is a drone flight.
4. **Every value on screen is real** (pills come from the shot specs).
5. **Hard-to-see effects get three proofs**: Flicker ×3–4, Heat, then a Loupe
   or a debug view.
6. **Sound**: game sound under everything (ducked under voice), a low hit on
   every card, a soft "click" on every flicker toggle, a whoosh on drone
   departures. Music: one electronic track, ~100 bpm, cuts land on beats.

## Voice
| Speaker | Who | Base delivery (TTS `instruct`) |
|---|---|---|
| **Aiden** | narrator | "calm, precise documentary narrator, slight warmth, unhurried" |
| **Ryan** | co-host | "quick, curious, a bit cheeky sports caster" |
Lines are short on purpose: TTS sounds best under ~15 words.

---

## 00 · Cold open — "Everything off" (40 s)
**Location**: dark corridor with a lava pool nearby; a rocket kill (best demo moment).
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 00a | Black. A rocket's hiss. Fade in on a corridor, stock look (everything OFF). | slow `dc move` towards the fight, 0.25× | — |
| 00b | Impact. **Freeze.** | `dc freeze` 20 s; `dc orbit` 200°, radius tightening, ease smooth | Aiden *(low, intimate)*: "This is one frame of Quake." |
| 00c | Still orbiting. Layers switch on one by one, each with a thump and its PR number flying to the right edge: #11 lava → #5 light & shadows → #6 smoke → #7 AO, bounce light → #12 blood, wet floor → #13 rocket, shockwave → #8 flare, dirt → #9 edges → #4 grade. | orbit continues; `dc vertigo` on the last layer | Aiden: "Twenty-seven years old." … "Let's take it apart." |
| 00d | Heat over the full frame for one second: every changed pixel glows lime. | hold | Ryan *(playful)*: "Or put it back together." Aiden: "That too." |
| 00e | Unfreeze: the explosion completes at 0.25×, then cut to black on the beat. | — | — |

## Title (10 s)
Wordmark assembles from chipped-stone fragments; subtitle types in:
**"14 pull requests · ~66,000 lines · one frame at a time"** (65,964 code lines summed from edit/cards-sources.txt; LUT tables and other data excluded)**.

## The map (10 s)
Metro map: three lines (Foundations · Light and matter · Built on top), 14
stations, dependency arrows. Camera of the graphic glides along line 1.
Aiden: "Fourteen pull requests. Each one stands alone… or says exactly what it stands on."

---

## Wave 1 — Foundations

### 01 · Fixes and housekeeping (20 s)
Countdown pill top-right: **5 fixes · 15 s**.
| Shot | Picture | VO |
|---|---|---|
| 01a | Shotgun at a wall, Flicker: puff from the floor → puff from the barrel. | Ryan: "Five fixes. Fifteen seconds. Go." |
| 01b | Water seen from above, Heat: the double pass gone. | Aiden: "Water drawn once, not twice." |
| 01c | Code crawl of `tr_texunits.h`, lime highlight on the table. | Aiden: "Every texture unit in one table, checked when it compiles." |
| 01d | Three quick text cards: macOS fixes · long console lines · solo games keep running with the menu open. | Aiden: "And three that only your Mac would notice." |
| 01e | Countdown hits 0. | Ryan: "That's it?" Aiden: "Fixes get merged. Effects get explained." |

### 02 · Demo and video tools (45 s)
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 02a | Vertical split, two stopwatches: both seek to minute 9. Left (`cl_demoFastSeek 0`) walks; right (`1`) lands at once. | locked | Aiden: "Jumping through a demo used to mean watching it. Now it just… lands." |
| 02b | Rail sweep, Grid 2×2: `cl_aviShutter` 0 / 90 / 180 / 360. | `dc spin` fast | Aiden: "Video capture with real motion blur — a film shutter, in degrees." |
| 02c | Rocket flyby at 0.25× with `cl_aviMotionBlur 16`, a long smear. | `dc chase` on the missile | — |
| 02d | Dutch angle. | `dc roll 8` | Ryan: "So everything in this video…" Aiden: "…was captured with this." Ryan: "Including me?" Aiden: "You were recorded separately. Thankfully." |

### 03 · Sprites and HD materials (35 s)
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 03a | Explosion in a floor–wall corner. Flicker: hard line where the sprite cuts the wall ↔ soft fade. | TV zoom into the corner | Aiden: "An explosion is a flat picture. Where it meets a wall, it used to show the cut." |
| 03b | `r_softSprites 2` debug for 1 s: red/green where it fades. Loupe. | hold | Aiden: "Now it fades into the wall, by depth." |
| 03c | Parallax floor at grazing angle; Wipe of `r_parallaxGrazing`. | `dc move` 10 units above the floor | Aiden: "HD materials, and depth that stops smearing at low angles." |

### 04 · Colour grading (30 s)
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 04a | A frozen, colourful frame as a 3×3 Grid of presets, names under each. | — | Aiden: "Ten looks for the whole image." |
| 04b | Grid collapses into one preset; pill sweeps `r_filmLutStrength 0 → 1`. | slow push-in | Aiden: "Blend them in as far as you like." |
| 04c | Big number card: 359,420 / 655 (tr_film.c + film_fp.glsl, git diff --numstat against the upstream base). | — | Ryan: "Three hundred and fifty-nine thousand lines?" Aiden: "Colour tables. The code is six hundred and fifty-five." Ryan: "Most of this PR is numbers." Aiden: "Most of every PR is numbers. These are honest about it." |

**Transition to wave 2**: drone pulls up out of the map into the metro map;
line 2 lights up; dive into a dark corridor.

## Wave 2 — Light and matter

### 05 · Effect lights, shadows, volumetric light (60 s)
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 05a | Rocket fired down a dark corridor with a pillar. Flicker of `cg_lightFx`: the flash has a temperature now. | `dc chase` behind the rocket, 0.25× | Aiden: "An explosion's light used to be a white flash. Now it cools — white, orange, red." |
| ~~05b~~ | **Cut**: effect-light shadows don't read at film size (burst beside a pillar, one-take live toggle: floor wedge ΔY +0.63 vs 0.16 floor). Engine follow-up. | — | — |
| 05c | Freeze mid-flight. Sweep `r_dlightVolumetricStrength 0 → 0.07` (0.15 washes the frame out). | `dc orbit` 120° | Aiden: "Light in the air, too. The blast lights the dust around it." |
| ~~05d~~ | **Cut**: the first-person gun is never drawn in demo playback, and `r_dlightModelMax` only bites on it. The cvar stays on the card. | — | — |
| 05e | — | `dc roll 6` | Ryan: "It's a light. It moves." Aiden: "Every frame, in real time. The bill is in the corner." |
Footer: measured ms (cg_lightFx +0.57, volumetric +0.13).

### 06 · Particles and smoke (60 s)
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 06a | Rocket trails, bullet time; the camera flies *through* the volumetric smoke. | `dc key` drone through the trail | Aiden: "Smoke used to be stickers." |
| 06b | Grid 2×2 on the cold-open freeze: off / lit (1) / volumetric (2), the fourth cell the cvar card with costs. | locked | Aiden: "Now it's lit by what's around it… or a real volume, simulated on the GPU." |
| 06c | A player runs through an old trail; Flicker of `r_smokeTurbulence`: the trail tears into eddies. | `dc follow` low | Aiden: "Run through it, and it moves out of your way." |
| 06d | Ambient montage: dust in a beam, then fish. | slow pushes | Ryan: "Fish." Aiden: "Fish." |

### 07 · Screen space: AO, TAA, bounce light (60 s)
The subtle chapter: three proofs per effect.
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 07a | Stairwell + player on the floor. Flicker ×4 of `r_ao` (contact shadows cut: only ~2× the noise floor at the feet even in direct sun; engine follow-up). | slow crane down the stairs | Aiden: "Ambient occlusion. Light gets lost in the corners." |
| 07b | — | `dc roll 8` | Ryan: "I genuinely can't see it." |
| 07c | Heat: corners glow lime. Then `r_aoDebug 1` buffer alone. | hold | Aiden: "Then look here." |
| 07d | Thin railings and wires, Loupe 4×: crawling jaggies ↔ still edges (`r_taa`). | slow pan | Aiden: "Temporal anti-aliasing. Edges that stop crawling." |
| 07e | Lava beside a grey wall; Flicker of `r_ssgi`: the wall turns red. Heat confirms. | `dc rack` lava → wall | Aiden: "And light that bounces: the lava paints the rock." |

### 08 · Map lights (50 s)
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 08a | Outdoor map, camera turns towards the sun through a gap: god rays (`r_sunShafts`), Flicker. | `dc move` with a slow pan | Aiden: "Sunlight you can see in the air." |
| 08b | A lamp cone meeting a floor: hard cut ↔ soft fade; `r_softBeams 3` debug for 1 s. | TV zoom | Aiden: "Light beams that fade where they meet the world." |
| 08c | Explosion close to camera: lens flare ghosts + dirt light up (Flicker). | locked, 0.25× | Aiden: "And a lens that reacts to it." |
| 08d | Slow push-in to a lamp; insects circle it. | `dc move` + `dc rack` to the insects | Ryan: "Somebody modelled moths." Aiden: "Somebody modelled moths." |

### 09 · Edge chips (60 s) — see the shot-by-shot table in `treatment.md`
Add to it: enter with a **drone** skimming a ledge, and a `dc rack` from a
player to the chipped corner at 0:22.

### 10 · Demo camera director (45 s)
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 10a | Split: left a console typing `dc orbit 61 67 3 180 40 0 200`, right the camera doing it. | — | Aiden: "A camera language. Twenty-six commands, in demo time." |
| 10b | Four cameras in a 2×2: orbit · vertigo · rack focus · freeze. | as named | Aiden: "Orbits. Dolly zooms. Focus pulls. And time, stopped." |
| 10c | A drone flight replayed with its spline drawn over the frame. | `dc key` | Ryan: "Wait. Every shot in this video…" Aiden: "…was directed with this." Ryan: "By whom?" Aiden: "Next chapter." |

**Transition to wave 3**: metro map, line 3 lights up; dive into lava.

## Wave 3 — Built on top

### 11 · Lava and water (60 s) · needs #5 #6
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 11a | **Reveal**: dolly zoom over a lava pool. | `dc vertigo` | Aiden: "Lava used to be a scrolling texture." |
| 11b | Grid 2×2 of `r_lava` 0 / 1 / 2 / 3, then full screen at 3. | low `dc move` across the surface | Aiden: "Now it has a crust. Cracks that glow. Bubbles that burst… and light the room." |
| 11c | Heat haze: the far wall wobbles above the lava, still higher up (Flicker of `r_heatHaze`). | locked | Aiden: "Hot air bends the light, then fades a few metres up." |
| 11d | Underwater, looking at the pool floor: caustics (Flicker). | `dc move` under the surface | Aiden: "And under water, the light ripples." |

### 12 · Blood, reflections, wet floors (50 s) · needs #5 #6
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 12a | Rail kill on a polished floor, bullet time, camera at floor level. | `dc freeze` + low `dc orbit` | Ryan: "Viewer discretion." Aiden: "Physics discretion." |
| 12b | The pool reflects the room (`r_ssr` Flicker). | hold | Aiden: "Liquid blood, reflections that follow the surface…" |
| 12c | Time-lapse 8×: the stain dries, the sheen fades (`r_wetness`). | locked | Aiden: "…and floors that stay wet, then dry." |
| 12d | Footer note: **off by default; blood in live games stays off unless you ask.** | — | — |

### 13 · Weapons (60 s) · needs #3 #5 #6
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 13a | Grid 3×2: the six rail styles firing at the same wall in the same frame. | locked | Aiden: "Six rails." |
| 13b | Lightning catalogue: 21 styles, 0.4 s each, names in pills, on the beat. | locked | Ryan: "Twenty-one lightning guns?" Aiden: "Twenty-one styles. One gun." |
| 13c | Plasma goo with lensing, gauntlet styles, 1 s each. | `dc spin` | — |
| 13d | Rocket into a stone wall, bullet time: impact debris. | `dc freeze` + orbit | Aiden: "Hits break the wall… a little." |
| 13e | Close rocket: the view bends in a ring (`r_shockwave`), Flicker. | handheld `dc shake` | — |

### 14 · Spectator views, exposure per camera (45 s) · needs #10
| Shot | Picture | Camera | VO |
|---|---|---|---|
| 14a | Live split of two players: one in a bright atrium, one in a dark corridor. | `broadcast split` | Aiden: "Two players, two cameras, one client. No server help." |
| 14b | Before/after: the bright view used to darken the other; now each keeps its own exposure. | — | Aiden: "Each camera adapts to its own light." |
| 14c | `broadcast pip`, then `broadcast wipe` — used as the transition into the finale. | — | Ryan: "Can we see all of it?" Aiden: "All of it." |

## Finale (40 s)
| Shot | Picture | Camera | VO |
|---|---|---|---|
| F1 | Best moment of the best demo, everything on, full speed, music peak. | drone + TV zooms, fast cuts on the beat | — |
| F2 | The same moment, Wipe everything off ↔ on, then bullet time orbit. | `dc freeze` + `dc vertigo` | Aiden: "Almost every effect you saw is off by default." |
| F3 | — | — | Aiden: "Every one is a setting. Every one shows its cost." Ryan: "And every one is ridiculous." Aiden: "That's not a technical term." |

## End card (8 s)
Wordmark · "Fourteen pull requests". No URL or handle: the film names nobody.
*(Optional line, pending decision: "Written, directed, captured, edited and voiced by AI agents.")*
