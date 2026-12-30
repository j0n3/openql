# OpenQL Olympics — showcase film script

6–8 min, 2560×1440 60 fps, English narrator (Qwen3-TTS, voice Aiden), on-screen captions (event name + one-line rule from the event table, fork-build d99743d9), no music (music_cues in the EDL). Game sound and the in-game announcer (O-48) stay in.

Captions: `comp/captions.json` → `comp/olygfx.py` (PNG overlays). VO: `vo/script.tsv` → `vo/film/<id>-Aiden.flac` (take picks in `vo/film/picks.json`, checked by ASR: `vo/asr.json`).
VO total 194 s.

## Cold open — the stadium (~0:00–0:35)

Shots: 00a drone approach · 00b high orbit (title card) · 00c sprint dolly

- **VO 00-01** (4.4 s): One stadium. Forty-three events. All of it in a single map.
- **VO 00-02** (3.6 s): Welcome to the Olympics, a new game mode for OpenQL.
- title card: Olympics / A new game mode for OpenQL

## How a round works (~0:35–1:10)

Shots: 01a intro banner · 01b practice + 3-2-1-GO (announcer) · 01c TAB board · 01d podium

- **VO 01-01** (5.0 s): Every event is a short round of its own. First, the rules, right there on screen.
- **VO 01-02** (3.1 s): Then thirty seconds of practice, where nothing counts.
- **VO 01-03** (5.1 s): Then the real thing. Marks go up on the board, and the top three take the podium.
- **VO 01-04** (6.7 s): Players drop in and out whenever they like. The server keeps the records, and every player's personal bests.

## 01 The track

Shots: 02f wide lanes · 02a timetrial · 02b hurdles · 02c sprint heat · 02d 200 m bend · 02e relay

- **VO 02-01** (5.2 s): We start on the track. Eight lanes: a hundred metres flat, and a hundred over hurdles.
- **VO 02-02** (4.5 s): The sprint final runs in heats. Everyone leaves on the same GO.
- **VO 02-03** (5.2 s): Two hundred metres round the bend, and a relay that hands the race from one teammate to the next.
- zone title: 01 THE TRACK — Eight lanes round the oval
- caption `timetrial`: **Time trial** — From the start box to the finish line, as fast as you can.
- caption `hurdles`: **100 m hurdles** — Clear the hurdles and reach the finish, fast.
- caption `sprint`: **Sprint final** — All start on GO; your best time to the finish counts.
- caption `run`: **200 m run** — Round the bend in lanes 1 to 4, then the straight; no jumps.
- caption `relay`: **Relay** — Teams of 2 to 4 run the 100 m in turn; team time counts.

## 02 The infield

Shots: 03a longjump · 03b padjump · 03c strafe venue · 03d strafejump lane · 03e rjhigh tower

- **VO 03-01** (6.6 s): Inside the oval, the jumping lanes. Long jump: run up, hop if you like, and take off before the line.
- **VO 03-02** (4.5 s): On the jump pad, the pad does the launching. Air strafing does the rest.
- **VO 03-03** (5.6 s): Then strafe speed, the strafe jump, and one rocket straight up the scale tower.
- zone title: 02 THE INFIELD — Jumping lanes inside the oval
- caption `longjump`: **Long jump** — Run up (hops are fine), jump over the line, land in the pit.
- caption `padjump`: **Jump pad long jump** — Hit the jump pad, air strafe, land in the pit.
- caption `strafe`: **Strafe speed** — From standing, strafe to top speed in 5 seconds.
- caption `strafejump`: **Strafe jump** — From the flag, build speed; your gate speed counts.
- caption `rjhigh`: **Rocket high jump** — One rocket from the ground; the highest point counts.

## 03 The basement

Shots: 04a platforms drone · 04b icefall

- **VO 04-01** (5.8 s): Down in the basement, ten lanes of colour platforms over lava, from white belt to black.
- **VO 04-02** (5.9 s): And the ice platform. Push everyone else off, while the rings sink into the lava.
- zone title: 03 THE BASEMENT — Under the stadium, over the lava
- caption `platforms`: **Colour platforms** — Clear each colour's platforms; lava sends you back.
- caption `icefall`: **Ice platform** — Last one standing: push the others into the lava.

## 04 The Olympic park

Shots: 05a park aerial

- **VO 05-01** (4.6 s): North of the stadium lies the Olympic park, with a plot for each family of events.
- zone title: 04 THE OLYMPIC PARK — One plot for each family of events

## 05 Jumps

Shots: 06a circlejump · 06b rampjump · 06c trampoline · 06d drop

- **VO 06-01** (5.9 s): The jumps plot. A circle jump, a ramp, and five trampolines to bounce across.
- **VO 06-02** (5.2 s): And a seventy-metre tower to step down, platform by platform, without getting hurt.
- zone title: 05 JUMPS — Movement jumps, no weapons
- caption `circlejump`: **Circle jump** — From standing, one circle jump over the line.
- caption `rampjump`: **Ramp jump** — Run up the ramp, jump off its top edge, land in the pit.
- caption `trampoline`: **Trampolines** — Bounce from pad to pad, then land on the target's centre.
- caption `drop`: **Controlled fall** — Step down the tower, platform to platform, unhurt.

## 06 The circuit

Shots: 07a bhopcurve · 07b slalom · 07c obstacles · 07d teamtrial

- **VO 07-01** (4.5 s): The circuit: a bunny hop curve, a slalom, and an obstacle course.
- **VO 07-02** (6.1 s): In the team time trial, the whole team races the same S, and the last one home sets the time.
- zone title: 06 THE CIRCUIT — Gates, poles and obstacles
- caption `bhopcurve`: **Bunny hop curve** — An S of three lanes and two bends; any technique goes.
- caption `slalom`: **Slalom** — Pass each pole on its white line's side; a miss or touch: +2 s.
- caption `obstacles`: **Obstacle course** — Steps, gaps, beam, low tunnel; a fall sends you back.
- caption `teamtrial`: **Team time trial** — Race the S as a team; your last one in sets the time.

## 07 The ice rink

Shots: 08c rink aerial · 08a iceline · 08b icecircuit

- **VO 08-01** (5.2 s): Then the ice rink. No grip, no stopping, and two hairpins to get round.
- zone title: 07 THE ICE RINK — No grip, no stopping
- caption `iceline`: **100 m on ice** — 100 m straight on slippery ice, from a standing start.
- caption `icecircuit`: **Ice circuit** — Three lanes, two hairpins on ice; a missed gate is a foul.

## 08 The tower

Shots: 09j plot wide · 09a rjlong · 09d rjdouble · 09e pcheight · 09f pctime · 09b pcledges · 09g gjlong · 09h gjplatform · 09i rpcombo · 09c rjtunnel

- **VO 09-01** (4.3 s): The tower plot is for weapons. Rocket jumps, for distance and for height.
- **VO 09-02** (8.0 s): Plasma climbs: a sixty-four-metre wall, a twenty-four-metre race to the top, and six floors of holes to weave through.
- **VO 09-03** (5.7 s): Grenade jumps, a rocket-and-plasma combo, and a hundred and twenty-eight metres of rocket tunnel.
- zone title: 08 THE TOWER — Rockets, plasma and grenades
- caption `rjlong`: **Rocket long jump** — One rocket from the flag; land far past the line.
- caption `rjdouble`: **Double rocket jump** — Two rockets, the 2nd in the air; the top counts.
- caption `pcheight`: **Plasma climb, height** — Plasma climb the wall; 5 seconds, the top counts.
- caption `pctime`: **Plasma climb, time** — Plasma climb to the top of the 24 m wall.
- caption `pcledges`: **Plasma climb, ledges** — Climb up through the holes, weaving to the top.
- caption `gjlong`: **Grenade long jump** — Run up, grenade jump over the line, land far.
- caption `gjplatform`: **Grenade platforms** — Grenade jump up to the top platform; time counts.
- caption `rpcombo`: **Rocket and plasma** — Rocket over the strip, plasma up the wall.
- caption `rjtunnel`: **Rocket tunnel** — Through the 128 m tunnel; average speed counts.

## 09 The range (first person)

Shots: 10j range aerial · 10a flickrail POV · 10b lgtrack POV · 10c raildist POV · 10d runrail POV · 10e runrail 3rd · 10f skeet POV · 10g skeet wide · 10h flyingtarget · 10i rocketmove

- **VO 10-01** (3.8 s): The shooting range. Every shooter sees only their own targets.
- **VO 10-02** (5.0 s): Flick rail. Ten targets, one at a time, as fast as you can.
- **VO 10-03** (3.5 s): Lightning tracking. Keep the beam on the target for ten seconds.
- **VO 10-04** (6.2 s): Long rail. Every target further away than the last. One miss, and it's over.
- **VO 10-05** (8.7 s): Run and rail. Two hundred metres, eighteen targets, and six of them behind glass. Run past, turn round, shoot back.
- **VO 10-06** (4.2 s): Then skeet, a flying target, and a rolling ball for the rocket launcher.
- zone title: 09 THE RANGE — Aim events: your targets, nobody else's
- caption `flickrail`: **Flick rail** — Rail 10 targets that pop up one by one around you, fast.
- caption `lgtrack`: **Lightning tracking** — Keep the lightning on the moving target for 10 s.
- caption `raildist`: **Long rail** — Rail targets further away each time; one miss ends it.
- caption `runrail`: **Run and rail** — Run 200 m, rail the 18 targets; 6 are behind glass.
- caption `skeet`: **Skeet** — Shoot the 20 discs thrown from the two houses.
- caption `flyingtarget`: **Flying target** — Hit the flying target as many times as you can in 30 s.
- caption `rocketmove`: **Moving target** — 10 rockets at the rolling ball; closer blasts score more.

## 10 The slide lap

Shots: 11b slide drone · 11a ride through the banked curve

- **VO 11-01** (7.0 s): Around the outside of the stadium runs the slide lap. The floor slides, and strafing on it builds speed, fast.
- **VO 11-02** (4.5 s): Banked curves, twenty-one checkpoints, and well over a kilometre to the line.
- zone title: 10 THE SLIDE LAP — Round the outside of the stadium
- caption `slidelap`: **Slide lap** — Round the stadium; strafe on the slide floor to gain speed.

## 11 The tunnel

Shots: 12a tunnelplasma · 12b tunnelrocket · 12c tunnelbfg

- **VO 12-01** (3.7 s): Underneath it, the same lap again, in a tunnel.
- **VO 12-02** (7.2 s): Four steps stand in the way. Climb them with the plasma gun, or fly over them with rockets, or with the BFG.
- zone title: 11 THE TUNNEL — Under the slide lap
- caption `tunnelplasma`: **Plasma tunnel race** — One lap underground; plasma climb up the steps.
- caption `tunnelrocket`: **Rocket tunnel race** — One lap underground, rocket jumping up the steps.
- caption `tunnelbfg`: **BFG tunnel race** — One lap underground, BFG jumping up the steps.

## 12 Combined, and the rest

Shots: 13a pentathlon banner · (podium/HUD reprise)

- **VO 13-01** (6.5 s): The pentathlon strings five events together. Every mark scores points, and the total decides.
- **VO 13-02** (5.4 s): Medals, server records, personal bests, and an announcer to call it all.
- **VO 13-03** (4.5 s): Play it with Quake 3 or CPM physics. Each keeps its own records.
- zone title: 12 COMBINED — Five events, one score
- caption `pentathlon`: **Pentathlon** — Five events in a row; marks give points and the sum counts.

## End

Shots: 14a pull-back

- **VO 14-01** (1.8 s): Forty-three events, so far.
- **VO 14-02** (1.6 s): And more still coming.
- end card: and more still coming...
