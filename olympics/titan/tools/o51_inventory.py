#!/usr/bin/python3 -I
"""o51_inventory.py - add the O-51 takes to inventory.json (old entries kept, marked superseded).

  o51_inventory.py            -> olympics/inventory.json + copies in review/olympics/ and the kit

For each delivered id in NOTES: a new entry with the same fields as mkinventory.py writes (path, duration, look,
sound, demo + range, camera, event, moments in take seconds, flaws, build commit, proxy/sheet of <id>-o51), placed
right after the old one; the old entry gets "superseded_by": "<id>-o51" (its file is untouched). Re-running
replaces the O-51 entries (keyed by review_take_id) and leaves the rest as they are.
"""
import json, os, shutil, sys, time

os.environ["SHOWCASE_HOME"] = "/home/j0n3/showcase/olympics/home-o51"
os.environ["SHOWCASE_BUILD"] = "/home/j0n3/showcase/build-oly2"
TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS)
import mkinventory  # noqa: E402  (moments(), probe(); DEMOS = home-o51 demos through SHOWCASE_HOME)
import o51  # noqa: E402

INV = "/home/j0n3/showcase/olympics/inventory.json"
REVIEW = "/home/j0n3/showcase/review/olympics"
KIT = "/home/j0n3/showcase/olympics/kit/olympics/titan/inventory.json"
PARTICLES = "preset ultra's ambient particles show as floating specks / soft out-of-focus discs near the camera"
SHIELD = "the first ~0.4 s show the yellow spawn-protection shell of the event start (respawn at GO): trim it"
SOLO = ("solo view events (O-39): only the followed bot is drawn, the others play the same event unseen")

# per id: moments (take seconds, besides the server log lines), flaws, poster, in/out the edit should use
NOTES = {}
exec(open(os.path.join(TOOLS, "o51_notes.py")).read())

NOT_DELIVERED = {
    "gjlong with a bot": "the gjlong bot pilot never makes a jump in a2d51397: it walks to its grenade spot 160 u "
                         "before the line and backs off down the runway, but no grenade leaves (skill 5: 0 grenades "
                         "in 60 s; six skill-5 bots for 45 s: 0 marks; skill 1: one grenade in 45 s, no jump; every "
                         "round ends 'results ... 0 players' + 'no_marks'). 09g stays the v2 venue shot "
                         "(demos home-o51/baseq3/demos/oly-gjlong-o51x/y/z)",
    "rjhigh at the scale tower": "rjhigh has no station (O-51: 'standing under 1024 u of open sky'), so the bot "
                                 "jumps where it spawns, the lobby spawns in the west infield (-3650,-640), ~7000 u "
                                 "from the scale tower in the east infield; 03e shows the real jump there",
}


def main():
    inv = json.load(open(INV))
    takes = [t for t in inv["takes"] if not str(t.get("review_take_id", "")).endswith("-o51")]
    for t in takes:
        t.pop("superseded_by", None)
    out = []
    for t in takes:
        out.append(t)
        sid = t["id"]
        note = NOTES.get(sid)
        if not note:
            continue
        path = o51.take_path(sid)
        meta = json.load(open(os.path.splitext(path)[0] + ".json"))
        dur, w, h, fr, audio = mkinventory.probe(path)
        start, end = meta["start"], meta["end"]
        s = o51.SHOTS[sid]
        rid = sid + "-o51"
        moments = note.get("moments", []) + mkinventory.moments(meta["demo"], start, end, s["event"])
        moments.sort(key=lambda m: m["t"])
        new = {
            "id": sid, "path": path, "duration_s": round(dur, 3), "size": [w, h], "fps": fr, "look": s["look"],
            "has_sound": audio,
            "codec": "HEVC NVENC constqp 14 (master), yuv420p BT.709" + (", FLAC 48 kHz game sound" if audio else ""),
            "event": s["event"], "demo": meta["demo"] + ".dm_91", "demo_range_s": [start, end],
            "demo_path": os.path.join(mkinventory.DEMOS, meta["demo"] + ".dm_91"),
            "camera": meta["spec_content"].get("camera", []),
            "extra_cvars": meta["spec_content"].get("base_cvars", {}), "timed": meta["spec_content"].get("timed", []),
            "what": s["notes"], "moments": moments, "flaws": note.get("flaws", []),
            "poster_s": note.get("poster", round(dur / 2, 2)),
            "edit_range_s": note.get("edit"), "mark": note.get("mark"),
            "proxy": "%s/proxies/%s.mp4" % (REVIEW, rid), "sheet": "%s/sheets/%s.jpg" % (REVIEW, rid),
            "proxy_url": "http://titan.local:8765/olympics/proxies/%s.mp4" % rid, "take_name": os.path.basename(path),
            "review_take_id": rid, "sheet_url": "http://titan.local:8765/olympics/sheets/%s.jpg" % rid,
            "build_commit": meta["build"]["commit"], "build_dirty": meta["build"]["dirty"],
            "render_wall_s": meta.get("render_wall_s"), "bytes": os.path.getsize(path),
            "take_json": os.path.splitext(path)[0] + ".json", "supersedes": t.get("review_take_id", sid),
            "o51": True}
        t["superseded_by"] = rid
        out.append(new)
    inv["takes"] = out
    inv["generated"] = time.strftime("%Y-%m-%dT%H:%M:%S%z")
    inv["o51"] = {
        "note": "O-51 reshoot (2026-12-30): every event has a bot pilot in fork-build a2d51397; the venue-only takes "
                "are superseded by '<id>-o51' entries (same id, placed right after the old one, which keeps its file "
                "and gets superseded_by). Readers that index by id must skip entries with superseded_by.",
        "build": "fork-build a2d513978915bbf675d5eba5ba388b616e1e5238 (/home/j0n3/showcase/build-oly2, branch "
                 "showcase-oly2)",
        "map": "oly_stadium.pk3 sha256 0473d7d8273bc513cfd9688547f40d40dd7ab67e62af312afdf484ed4b869f48: the same "
               "file as v1/v2; gen_stadium.py at a2d51397 writes a byte-identical .map, station json, shader and "
               "textures to d99743d9's (the only stadium change is a docstring in venues/range.py) and the packed "
               "announcer sounds did not change",
        "home": "/home/j0n3/showcase/olympics/home-o51 (own fs_homepath: the engine extracts each build's gamecode "
                ".so into the home)",
        "demos": "home-o51/baseq3/demos/oly-<event>-o51x (plans/p5-o51-solo.json, p6-o51-icefall.json; olyctl "
                 "session o51x with com_build 1, name OpenQL, oly_ghost 0, oly_physics cpm)",
        "not_delivered": NOT_DELIVERED}
    nd = dict(inv.get("not_delivered", {}))
    for k, sid in (("08b with a bot", "08b"), ("icefall elimination", "04b")):
        if k in nd and sid in NOTES and not nd[k].startswith("resolved"):
            nd[k] = "resolved by the O-51 reshoot (%s-o51); in v2: %s" % (sid, nd[k])
    nd.update(NOT_DELIVERED)
    inv["not_delivered"] = nd
    json.dump(inv, open(INV, "w"), indent=1)
    for dst in (os.path.join(REVIEW, "inventory.json"), KIT):
        shutil.copy(INV, dst)
    print("%d entries (%d O-51) -> %s" % (len(out), sum(1 for x in out if x.get("o51")), INV))


if __name__ == "__main__":
    main()
