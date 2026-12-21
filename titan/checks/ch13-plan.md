# Ch13 weapons rebuild: scouting plan (main unit), before shooting

Source: `tools/scout_weapons.py` over the 1,351 j0n3 Steam demos the capture home plays (raw demo index). Results are in `review/checks/ch13-scout.json`; no player names are read or written.

## First-person gun: works

`cg_drawGun 1` draws the gun in plain demo POV (no director camera) and under `dc fp`. Checked on trinity at 554.6/554.7: `scout/13-weapons/scout-13-gun-{pov,fp}/`. Our looks set `cg_drawGun 0`, which was the only reason the gun never showed. No engine fix is needed. 05d (dynamic lights on the gun) can come back.

The gun is drawn centred, as `cg_drawGun 1` does.

## Moments: one per weapon, the demo player shooting, matched across styles with com_seed 1

| weapon | demo, map, time | why | range |
|---|---|---|---|
| rail | DOM deepinside 2025_10_10, rail at 74.575 (the 13a moment) | demo player's own rail, standing; seeded takes exist | mid |
| LG | DOM deepinside 2025_10_10, 66.68–72.18 (the 13b2 moment) | demo player fires 111 cells over 5.5 s, a long sustained beam | close to mid |
| plasma | CA ra3map13 2026_08_06, 106.40–110.98 | demo player fires 47 bolts in 4.6 s, 33 hits, standing; two other players are firing plasma too | **median 342 u** (mid) |
| gauntlet | CA aadm2 2026_10_12, kill at 162.25 | demo player's gauntlet kill, standing still | melee |
| shotgun fx | CA okremix 2026_11_16, kill at 1269.63 | demo player's shotgun kill, standing | close |
| grenade fx | CA 6plus 2025_09_10, 530.95–532.55 (3 grenades) | demo player's grenades, kill at 532.6 | mid |
| MG fx | to scout (MG was not in the first scan) | | |

**Plasma:** the current 13c1 moment (deepinside 105.35) hits at a **median of 24 u**: point-blank, so the bolts burst at the barrel. That is why "the plasma showed practically nothing". ra3map13 is mid-range, sustained and on the ground. The backups are overkill 2025_09_21 at 27.6 (2.6 s, median 542 u) and ra3map1 2025_12_10 at 1000.15 (5.8 s, median 343 u).

**BFG, nailgun, prox mine, chaingun:** none of the 1,351 demos has the demo player firing them (they are CA demos, where those weapons do not exist). We need another source for these:
- a short local recording on a map with those weapons;
- or demos by other players.

Their cg_weaponfx.c effects cannot be shot from the current library.

## Angles per style (about 4–5 s in the cut)

- **(a) first person:** demo POV with `cg_drawGun 1`, real speed, the firing moment.
- **(b) side:** `dc` camera perpendicular to the shot line, close enough that the beam, trail or bolts and the impact fill the frame, at 0.5×. It holds until the effect has decayed.
- **(c) wide:** a high, distant camera with the shooter and the target both in frame, the shot travelling and hitting, at real speed.
- **Pill:** `cg_railStyle 3 · Hypersonic` and so on.
- **STOCK:** each weapon starts with one beat in the stock look, from the same three angles.
- **Measuring:** every style is measured against style 0/1 on the matched takes, in an effect region (mean |ΔY| and % of pixels over 8). Anything that does not read gets flagged.
  - In today's 13a grid, rail style 2 vs style 1 is at the floor (region mean 1.49, 1.9 % of pixels), so it needs the close side angle.

## Scope and takes (one angle = one take, a few seconds each)

| block | states | takes |
|---|---|---|
| rail | STOCK + styles 1–6, × 3 angles | 21 |
| plasma | STOCK + styles 1–7, × 3 | 24 |
| gauntlet | STOCK + styles 0–3, × 3 | 15 |
| LG, full treatment | STOCK + the 6 strongest styles, × 3 (the strongest chosen by measuring all 21 on one side probe first) | 21 + 1 probe |
| LG montage | the remaining 15 styles in one first-person ride with `dc ramp` style switches, about 0.8 s each (like 13b2) | 1 |
| weapon fx | shotgun, grenade, MG, gauntlet fx: STOCK / fx 0 / fx 1, × side + wide | 24 |
| debris, shockwave | the three-state takes are already shot (13d3 seeded pair + STOCK; 13e 3s + STOCK) | 0 |

That is about 107 takes of 2–6 s:
- **GPU:** about 1.5–2 h behind the lock.
- **Disk:** about 8 GB at master quality, on /home overflow. /home has 27 GB free, and my superseded takes get deleted first.
- **Owner:** the main unit, on build-next with com_seed 1.

**Cut:** about 2 min, as you estimated; the grids stay as a closing recap. Shot generously; the user's length rules can trim later.

## Order once approved

1. Plasma (the user's note), then rail, LG, gauntlet, weapon fx.
2. For each weapon, short scouting stills of the three angles first, then the takes.
