# Olympics showcase — v3 render, deliverables and QC (Titan, 2026-12-30)

v3 = v2 with the **O-51 reshoot**: 13 venue-only shots replaced by takes of a bot actually doing the event
(fork-build a2d51397, every event has a bot pilot), plus the **OpenQL brand v2 graphics** (kit 85901676).
EDL `olympics-showcase.json` (make_edl.py), rendered with `tools/oly_edit.py` (edit.py + png overlays).

## Files (Titan)
| what | path | size |
|---|---|---|
| master (HEVC NVENC constqp 14 + FLAC, chapters) | `/home/j0n3/showcase/olympics/edit/olympics-showcase-v3.mkv` | 12.5 GB, 219 Mb/s |
| film mp4 (HEVC Main hvc1 50 Mb/s VBR + AAC 320k, faststart, BT.709 tv) | `/home/j0n3/showcase/olympics/edit/olympics-showcase-v3.mp4` = hard links `edit/olympics-showcase.mp4`, `review/olympics/final/olympics-showcase.mp4` and `…/final/olympics-showcase-v3.mp4` | 2.89 GB, 50.6 Mb/s |
| review mp4 (H.264 High 720p60 5 Mb/s + AAC 192k, faststart) | `/home/j0n3/showcase/review/olympics/final/olympics-showcase-v3-review.mp4` | 291 MB |
| edit proxy (edit.py, crf 20) | `/home/j0n3/showcase/review/olympics/edit/olympics-showcase-v3-proxy.mp4` | 313 MB |
| stems (game ducked / voice / sfx, 24-bit 48 kHz) | `/home/j0n3/showcase/olympics/edit/olympics-showcase-v3-stems/` | 3 × 125.5 MB |
| contact sheet, plan, music cues, chapters | `/home/j0n3/showcase/review/olympics/final/{contact-sheet-v3.jpg, olympics-showcase-v3-plan.txt, music-cues-v3.txt, olympics-showcase-v3.chapters.json}` | |
| check frames | `/home/j0n3/showcase/review/olympics/final/checks-v3/` (14 clip strips, 5 `brand-*.jpg`, 57 `captions/`) | |

The v2 film is kept: `edit/olympics-showcase-v2.mp4` and `review/olympics/final/olympics-showcase-v2.mp4` (the two
old hard links, renamed), master `olympics-showcase-v2.mkv`, stems `olympics-showcase-stems/`, review
`olympics-showcase-review.mp4`.
HTTP: `http://titan.local:8765/olympics/final/`. Duration **7:36.90** (27414 frames, 60 fps), 2560×1440 — v2 was
7:19.70 (+17.2 s).

## Graphics: OpenQL brand v2
Overlays regenerated with `python3 olympics/comp/olygfx.py build /home/j0n3/showcase/olympics/gfx-v2` (kit
85901676: Geist, light plates, white OpenQL lockup); `make_edl.py` points `GFX` at **`/home/j0n3/showcase/olympics/gfx-v2`**
(57 PNGs, same ids; the old `gfx/` is untouched). The title and end cards carry their own flat dark wash, so their
EDL `dim` is now 0 (was 0.25 / 0.3). The five first-person HUD captions keep `dy -260`: the new caption plate spans
y 998–1312, lifted to 738–1052, clear of the health/armour HUD (y ≥ 1216; checked on `brand-caption-hud.jpg`).
Brand check frames (`checks-v3/brand-*.jpg`, full 2560×1440): title (0:12.20), zone card (zone-track, 0:56.60),
caption on a third-person clip (cap-strafe, 1:56.00), caption on a HUD clip (cap-flickrail, 5:07.15), end card (7:33.30).
- logo: the OpenQL lockup, blue tile + white "OpenQL", on title and end; `olygfx.logo()` crops the 4096×1021 lockup PNG
  and scales it with its own aspect ratio (4.01:1), not stretched — matches on the frames;
- all text is Geist (`olygfx.py` loads only `brand/Geist-VF.ttf`);
- no lime, Barlow or old wordmark in the film's graphics: none of the 57 gfx-v2 PNGs has a lime pixel (scan for
  R 140–230, G > 200, B < 110), `olygfx.py` references no Barlow font or old wordmark file, and the five brand frames
  and all 57 caption frames show only the new plates and lockup. (Lime-ish specks in the picture are the game's own:
  preset-ultra ambient particles and the in-game HUD's rail icon; the QC contact-sheet labels are tool output, not film.)

## EDL changes (make_edl.py)
| clip | take | v2 in–out (s) | v3 in–out (s) | caption at/dur | game sound |
|---|---|---|---|---|---|
| infield-strafe | 03c → 03c-o51 | 0–4.2 | 0.3–6.1 (5.8) | 0.2/3.8 → 0.3/5.0 | yes |
| infield-strafejump | 03d → 03d-o51 | 0–4.5 | 0.6–7.3 (6.7) | 0.2/4.0 → 0.3/5.4 | off → on |
| infield-rjhigh | 03e → 03e-o51 (o51b) | 0.5–6.0 | 0.2–5.7 (5.5) | 0.3/4.9 | yes |
| base-platforms | 04a → 04a-o51 (o51c) | 0–9.5 | 0.2–10.0 (9.8) | zone 0.3/2.9, cap 3.4/5.8 | off → on |
| base-icefall | 04b → 04b-o51 (o51c) | 0–10.0 | 0–9.0 (9.0, −1.0) | 0.4/6.0 | off → on |
| circuit-obstacles | 07c → 07c-o51 | 0–5.5 | 0.7–9.2 (8.5) | 0.3/4.8 → 0.3/6.0 | yes |
| rink-circuit | 08b → 08b-o51 | 0–6.5 | 0.5–7.3 (6.8) | 0.3/5.8 → 0.3/6.0 | yes |
| tower-rjdouble | 09d → 09d-o51 | 0–3.7 | 3.9–7.6 (3.7) | 0.2/3.3 | yes |
| tower-pcheight | 09e → 09e-o51 | 0–3.7 | 0.6–6.3 (5.7) | 0.2/3.3 → 0.3/4.6 | yes |
| tower-pctime | 09f → 09f-o51 | 0–3.7 | 0.7–4.4 (3.7) | 0.2/3.3 | yes |
| tower-gjplatform | 09h → 09h-o51 | 0–3.7 | 3.3–9.8 (6.5) | 0.2/3.3 → 0.3/5.2 | yes |
| tower-rpcombo | 09i → 09i-o51 | 0–3.7 | 0.9–7.6 (6.7) | 0.2/3.3 → 0.3/5.4 | yes |
| range-rocketmove | 10i → 10i-o51 (o51b) | 0–5.0 | 1.6–9.6 (8.0) | 0.2/4.6 → 0.3/5.4 | yes |

Also: `takes` skips inventory entries with `superseded_by` (the venue takes stay in the inventory); `GFX` → gfx-v2;
title/end `dim` 0; outputs `-v3`; note updated. No clip grew by more than 3.0 s; 04b is 1 s shorter (after ~8.5 s of
the take only lava is left). Order, voice lines and their `at`, other clips, music cues (clip-relative) unchanged;
09g stays the v2 venue take (the gjlong pilot never jumps in a2d51397). `plan`: no warnings (no voice overlap, no voice
past the end, every overlay inside its clip). Absolute music cue times shift from the infield on
(`music-cues-v3.txt`; e.g. basement 2:07.40 → 2:11.20, tower 3:54.70 → 4:01.10, end card 7:14.10 → 7:31.30).

## Checks
- ffprobe: table above; mp4 27414 video frames, HEVC Main hvc1, AAC LC 48 kHz stereo, 456.90 s. Full decode of the
  master and the mp4 (`-v error`): no errors (both rc 0, empty error log).
- Captions: a frame at the middle of all 57 png overlays (`checks-v3/captions/`), looked at: all legible; each of the
  43 caption pills names the take's inventory event (43/43 match, `oly_checks.py`, which now skips superseded entries).
- Title card 0:08.9–0:15.5 and end card 7:31.3–7:36.9 present; the end fades to black.
- The 14 O-51 clips: three frames each (0.4 s in, middle, 0.4 s before the out) in `checks-v3/<n>-<clip>.jpg`, looked
  at: the bot is on screen doing the event in all 13 new clips (strafe hops onto the track; strafe jump through the
  gate; rocket launch and rise; white lane platforms; pushes on the ice and Sarge's fall at 2:29.0; steps, gaps, beam;
  the hairpin; rocket at the wall; climb past the 64 m top; climb over the 24 m top; both grenade jumps; strip jump and
  wall climb; rockets bursting at the ball); 09g is the venue.
- Black frames (blackdetect d 0.1, pix_th 0.10 on the edit proxy): none. The dips reach black for ~0.05 s only.
  freezedetect (−50 dB, 1 s) flags 0:24.0–0:25.5, 0:26.5–0:27.6 (01a HUD intro hold) and 7:07.5–7:09.0 (13a pentathlon
  banner hold): the same unchanged HUD clips as in v2, slow particle motion only. Nothing in the new clips.
- Audio (master FLAC): −17.3 LUFS integrated, LRA 16.5, true peak −3.1 dBTP (limiter at −1 dB never reached).
  Stems: voice −16.2 LUFS (TP −4.4), game ducked −24.5 LUFS (TP −3.8), sfx silent. Voice over ducked game, RMS per
  line: worst +8.4 dB (10-03, lightning gun, as in v2), then +10.9 (04-02, now over the icefall countdown), +11.7
  (10-05), +12.4 (01-03); median +32 dB. Voice lines play in script order 00-01 … 14-02.
- Game sound in the used range is digitally silent in 7 clips now (02f, 02d, 08c, 09j, 09g, 13a2; 11b nearly): v2 had
  ~18; all 13 O-51 clips carry game sound. Announcers in the new clips are their own event's (04b: "Three, two, one,
  Go! Last one standing").

## Known, not fixed
- 09g gjlong is still a venue shot: in a2d51397 its bot pilot walks to its grenade spot and backs off without a
  grenade leaving (skill 5: none in 60 s; 6 bots: 0 marks in 45 s; skill 1: one grenade, no jump).
- 03e rjhigh: rjhigh has no station, so the bot jumps at the lobby spawns, not at the scale tower (VO 03-03 still says
  "up the scale tower"; it plays over the strafe clip).
- 04b: the five bots not followed draw as translucent race ghosts; the round is over in 5 s, so no sinking rings.
- 04a: a camera cut inside the clip at the lane change (white → yellow, 2:18.1 film).
- VO 03-03 runs 0.07 s past the strafe clip into the strafe jump (was 1.7 s in v2); 07-02 still runs 0.74 s into the
  rink dip.
