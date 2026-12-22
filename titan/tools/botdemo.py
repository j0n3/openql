#!/usr/bin/env python3
"""botdemo.py - record a local demo of the demo player firing BFG, nailgun, prox launcher and chaingun.

None of the 1,351 Steam demos has the demo player firing those four (CA has none of them), so ch13 needs
its own source.  This is a local listen server on Titan (devmap, cheats), one paused bot with a generic
name ("Target") to keep the FFA match alive, and the engine's own demo recording.  Player names never
show in the film (captures run with cg_draw2D 0).

  botdemo.py [--name botfx-YYYYMMDD] [--map campgrounds]

Sequence: devmap <map> ffa, addbot, wait for the match, setviewpos to each firing spot, give all,
record, then per weapon: select, raise, +attack for a while, -attack, let the effect play out.
The firing spots and times go to <demo>.json next to the demo, for the shot specs.
Env as shoot.py (SHOWCASE_BUILD, SHOWCASE_GAME_DIR, SHOWCASE_HOME).
"""
import argparse
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shoot  # noqa: E402

# weapon number, give name, seconds of +attack, seconds to let it play out, spot (x y z yaw)
WEAPONS = [
    ("bfg", 9, 0.6, 3.0, (-628, -430, 24, 75)),
    ("nailgun", 11, 1.6, 2.5, (-628, -430, 24, 95)),
    ("prox", 12, 1.2, 3.0, (-628, -430, 24, 55)),
    ("chaingun", 13, 2.2, 2.5, (-628, -430, 24, 85)),
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", default="botfx-" + time.strftime("%Y%m%d"))
    ap.add_argument("--map", default="campgrounds")
    a = ap.parse_args()
    game = shoot.Game("botdemo", (1280, 720))
    log = {"demo": a.name + ".dm_91", "map": a.map, "weapons": []}
    with shoot.GpuLock():
        try:
            game.start({"sv_cheats": "1", "g_doWarmup": "1", "sv_timeout": "100000", "bot_pause": "1"})
            print(game.send("devmap %s ffa" % a.map, timeout=120))
            time.sleep(12)
            # QL FFA puts a local player in as a spectator: join first ("You must be alive to use this command").
            # No bot: campgrounds has no AAS (BotAISetupClient fails); alone, the server stays in warmup, where
            # weapons fire normally and nothing respawns the player.
            print(game.send("team f"))
            time.sleep(4)
            print(game.send("god\ngive all"))
            spot = WEAPONS[0][4]
            print(game.send("setviewpos %d %d %d %d" % spot))
            time.sleep(1.5)
            print(game.send("record " + a.name))
            t0 = time.time()
            time.sleep(1.0)
            for name, num, fire, rest, spot in WEAPONS:
                print(game.send("setviewpos %d %d %d %d\ngive all" % spot))
                print(game.send("weapon %d" % num))
                time.sleep(1.2)
                ts = time.time() - t0
                game.send("+attack")
                time.sleep(fire)
                game.send("-attack")
                log["weapons"].append({"weapon": name, "spot": spot, "fire_from_record_s": round(ts, 2), "fire_s": fire})
                time.sleep(rest)
            print(game.send("stoprecord"))
            time.sleep(1.0)
        finally:
            game.stop()
    out = os.path.join(shoot.HOME, "baseq3", "demos", a.name + ".json")
    json.dump(log, open(out, "w"), indent=1)
    print("demo log:", out, "| game log:", game.log)


if __name__ == "__main__":
    main()
