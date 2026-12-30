# Olympics showcase — delivery (picture lock v3, no music)

- Build: fork-build d99743d9 (Titan `/home/j0n3/showcase/build-oly`, branch `showcase-oly`) for the v1/v2 takes; the
  13 O-51 reshoots from fork-build **a2d51397** (`/home/j0n3/showcase/build-oly2`, branch `showcase-oly2`). Map
  `oly_stadium.pk3` sha256 0473d7d8… in both (the stadium generator output is identical at a2d51397).
- Graphics: OpenQL brand v2 (Geist, OpenQL lockup), `comp/olygfx.py` at 85901676 → `/home/j0n3/showcase/olympics/gfx-v2`.
- Final: `/home/j0n3/showcase/olympics/edit/olympics-showcase.mp4` (= `olympics-showcase-v3.mp4`) — 2560×1440, 60 fps,
  HEVC (hvc1) ~50 Mb/s, AAC 320k, **7:36.90**, 2.89 GB. Also http://titan.local:8765/olympics/final/olympics-showcase.mp4
- Master: `/home/j0n3/showcase/olympics/edit/olympics-showcase-v3.mkv` (HEVC constqp 14 + FLAC, chapters, 12.5 GB).
- Review copy: `/home/j0n3/showcase/review/olympics/final/olympics-showcase-v3-review.mp4` (720p60 H.264),
  http://titan.local:8765/olympics/final/olympics-showcase-v3-review.mp4
- Stems for music fitting: `/home/j0n3/showcase/olympics/edit/olympics-showcase-v3-stems/` (game ducked / voice / sfx).
  No final loudness pass (waits for music). Mix now −17.3 LUFS, TP −3.1.
- EDL: `edit/olympics-showcase.json` (from `edit/make_edl.py`); music cues with absolute times:
  `review/olympics/final/music-cues-v3.txt` on Titan.
- Script + VO: `script.md`, `vo/`. Captions/cards: `comp/`. Stills (43 events + 12 zones): `stills/` (13 events
  re-exported from the O-51 takes).
- Contact sheet: `review/olympics/final/contact-sheet-v3.jpg` on Titan; QC report `edit/QC-v3.md` (v2: `edit/QC-v2.md`;
  the v2 film stays as `olympics-showcase-v2.mp4` / `-v2.mkv`).

What changed since v2: the 14 venue-only events now have a bot pilot (O-51); 13 were reshot with the bot doing the event
(strafe, strafejump, rjhigh, platforms, icefall, obstacles, icecircuit, rjdouble, pcheight, pctime, gjplatform,
rpcombo, rocketmove); icefall now shows eliminations (Sarge slides into the lava) and icecircuit a full hairpin.

Known limits: gjlong (09g) is still a venue shot (its pilot never jumps in a2d51397); rjhigh is filmed where its bot
jumps (the lobby spawns), not at the scale tower; the `oly_event` console list isn't filmed; no medals on screen;
race mode draws the other runners as translucent ghosts; preset-ultra ambient particles show as floating specks; most
aim POVs have no gun model (r_znear 48); 7 clips have silent game sound (aerials/venues) — music will cover them;
VO 07-02 runs 0.7 s into the dip to the rink.
