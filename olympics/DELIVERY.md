# Olympics showcase — delivery (picture lock v2, no music)

- Build: fork-build d99743d9 (Titan `/home/j0n3/showcase/build-oly`, branch `showcase-oly`; oly_stadium.pk3 sha256 0473d7d8… from the d99743d9 install).
- Final: `/home/j0n3/showcase/olympics/edit/olympics-showcase.mp4` — 2560×1440, 60 fps, HEVC (hvc1) ~50 Mb/s, AAC, 7:19.70, 2.78 GB.
  Also http://titan.local:8765/olympics/final/olympics-showcase.mp4
- Master: `/home/j0n3/showcase/olympics/edit/olympics-showcase-v2.mkv` (HEVC constqp 14 + FLAC, chapters, 12.3 GB).
- Review proxy: `/home/j0n3/showcase/review/olympics/final/olympics-showcase-review.mp4` (720p60 H.264), http://titan.local:8765/olympics/final/olympics-showcase-review.mp4
- Stems for music fitting: `/home/j0n3/showcase/olympics/edit/olympics-showcase-stems/` (game ducked / voice / sfx). No final loudness pass (waits for music). Mix now −17.0 LUFS, TP −3.1.
- EDL: `edit/olympics-showcase.json` (from `edit/make_edl.py`), music cues with absolute times: `review/olympics/final/music-cues.txt` on Titan.
- Script + VO: `script.md`, `vo/`. Captions/cards: `comp/`. Stills (43 events + 12 zones): `stills/`.
- Contact sheet: `review/olympics/final/contact-sheet.jpg` on Titan; QC report `edit/QC-v2.md`.

Known limits: icecircuit is venue only (its bot never finishes a lap in d99743d9); icefall shows no fall (bots survived);
the `oly_event` console list isn't filmed (capture runs only in demo playback); no medals on screen (bots never get medals);
race mode draws the other runners as translucent ghosts; preset-ultra ambient particles show as floating specks (strongest in
the LG POV); most aim POVs have no gun model (r_znear 48 hides the start flag the bot stands in); 14 events without a bot pilot are venue shots;
~18 clips (aerials/venues) have silent game sound — music will cover them; VO 07-02 runs 0.7 s into the dip to the rink.
