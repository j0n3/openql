# Olympics showcase — v2 render, deliverables and QC (Titan, 2026-12-30)

EDL `olympics-showcase.json` (make_edl.py), rendered with `tools/oly_edit.py` (edit.py + png overlays).

## Files (Titan)
| what | path | size |
|---|---|---|
| master (HEVC NVENC constqp 14 + FLAC, chapters) | `/home/j0n3/showcase/olympics/edit/olympics-showcase-v2.mkv` | 12.3 GB, 224 Mb/s |
| film mp4 (HEVC Main hvc1 50 Mb/s VBR + AAC 320k, faststart) | `/home/j0n3/showcase/olympics/edit/olympics-showcase.mp4` (hard link in `review/olympics/final/`) | 2.78 GB |
| review mp4 (H.264 High 720p60 5 Mb/s + AAC 192k, faststart) | `/home/j0n3/showcase/review/olympics/final/olympics-showcase-review.mp4` | 279 MB |
| edit proxy (edit.py, crf 20) | `/home/j0n3/showcase/review/olympics/edit/olympics-showcase-v2-proxy.mp4` | |
| stems (game ducked / voice / sfx, 24-bit 48 kHz) | `/home/j0n3/showcase/olympics/edit/olympics-showcase-stems/` | |
| contact sheet, plan, music cues, chapters | `/home/j0n3/showcase/review/olympics/final/` | |
| 20 check frames | `/home/j0n3/showcase/review/olympics/final/checks/` | |

HTTP: `http://titan.local:8765/olympics/final/`. Duration 7:19.70 (26382 frames, 60 fps), 2560×1440.
AAC average bitrate reads lower than requested (≈200k / ≈150k): the native encoder spends less on the
long stretches of voice-only or silent sound.

## EDL changes
1. Master output moved from `/mnt/500ssd/...` to `/home/j0n3/showcase/olympics/edit/` (4 TB disk): the
   master is 12.3 GB and the SSD had 7.7 GB free.
2. v2: captions on the five first-person HUD clips (flickrail, lgtrack, raildist, runrail, skeet) lifted
   260 px (`"dy": -260`, new png overlay option). In v1 their rule line ran into the health/armour HUD
   at the bottom centre. Outputs renamed `-v2` (v1 files kept).
No timing, clip, voice or creative choice changed. `plan` reported no warnings (no voice overlap, no voice
past the end, every overlay inside its clip).

## Checks
- ffprobe: see table. Full decode of the master twice (both final encodes, `-v error`): no errors.
- Captions: a frame at the middle of all 57 png overlays, looked at: all legible; each of the 43 caption
  pills names the take's inventory `event` (43/43 match, `oly_checks.py`).
- Title card at 0:10 and end card 7:14–7:19.7 present; the end fades to black.
- Black frames: none outside the intended dips/fades (blackdetect d 0.1). freezedetect on the proxy flags
  0:24–0:27, 0:33.5, 5:48.4, 6:50–6:52 (HUD intro/POV holds); on the master the frame-to-frame change there
  equals the take's (~0.7 levels): slow particle motion only, not frozen.
- Audio (master FLAC): −17.0 LUFS integrated, LRA 15.1, true peak −3.1 dBTP, no clipping (limiter at −1 dB
  never reached). Stems: voice −16.2 LUFS (TP −4.4), game ducked −23.9 LUFS (TP −3.8), sfx silent (no sfx
  in the EDL). Voice over ducked game, RMS per line: worst +8.4 dB (10-03, lightning gun), typical +15 to
  +35 dB. Voice lines play in script order 00-01 … 14-02.

## Known, not fixed
- About 18 clips have digitally silent game sound in the used range (venue-only takes and some aerials:
  02f, 02d, 03e, 07c, 08b, 08c, 09d–09j, 13a2, 14a; 05a nearly silent). The takes themselves are silent
  there; music will cover it.
- 07-02 runs 0.74 s past the cut into the rink dip (3:35.8); left as is.
