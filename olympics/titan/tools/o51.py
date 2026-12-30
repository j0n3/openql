#!/usr/bin/python3 -I
"""o51.py - the O-51 reshoot: 14 events that were venue-only in v2, now with a bot pilot (fork-build a2d51397).

  o51.py write                              shots/<chapter>/<id>-o51.json from SHOTS below
  o51.py render <id> [<id> ...] [--force]   render (build-oly2, home-o51, takes on the 4 TB disk) + proxy + sheet
  o51.py still <id> <t> [<t> ...]           scouting stills (scout/<chapter>/<id>/)

Same tools as v1/v2 (shoot.py, oreview.py) with the environment pointed at the new build:
SHOWCASE_BUILD=/home/j0n3/showcase/build-oly2 (a2d51397), SHOWCASE_HOME=olympics/home-o51 (its own fs_homepath:
the engine extracts the build's gamecode .so into the home, so the v1/v2 home is left alone), takes in
/home/j0n3/showcase/olympics/takes/<chapter>/<id>/<look>-o51.mkv. Demos: home-o51/baseq3/demos/oly-<event>-o51x
(plans/p5-o51-solo.json, p6-o51-icefall.json, recorded with olyctl.py/olyrec.py).
"""
import json, os, subprocess, sys, time

TOOLS = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(TOOLS)
ENV = dict(os.environ, SHOWCASE_BUILD="/home/j0n3/showcase/build-oly2",
           SHOWCASE_HOME=os.path.join(ROOT, "home-o51"),
           SHOWCASE_TAKES=os.path.join(ROOT, "takes"))
BUILD = "a2d513978915bbf675d5eba5ba388b616e1e5238"
SUFFIX = "o51"
BASE = {
    "clean": {"cg_draw2D": "0", "cg_drawGun": "0", "cg_railTrailTime": "1500"},
    "hud": {"cg_draw2D": "1", "cg_drawGun": "0", "cg_gauntletFx": "0", "cg_railTrailTime": "1500"},
}
SHOTS = {}


def shot(sid, chapter, event, start, end, camera, look="clean", notes="", **k):
    d = dict(chapter=chapter, event=event, demo="oly-%s-o51x" % event, start=start, end=end, camera=camera,
             look=look, notes=notes)
    d.update(k)
    SHOTS[sid] = d


exec(open(os.path.join(TOOLS, "o51_shots.py")).read())   # the shot list (edited while scouting)


def suffix(sid):
    return SHOTS[sid].get("suffix", SUFFIX)   # retakes: o51b, o51c ... (takes are never overwritten)


def spec_path(sid):
    return os.path.join(ROOT, "shots", SHOTS[sid]["chapter"], sid + "-" + suffix(sid) + ".json")


def write():
    for sid, s in SHOTS.items():
        cv = dict(BASE[s["look"]])
        cv.update(s.get("cvars", {}))
        spec = {"id": sid, "chapter": s["chapter"], "event": s["event"], "demo": s["demo"],
                "start": s["start"], "end": s["end"], "look": "oly-ultra-" + s["look"], "camera": s["camera"],
                "commands": s.get("commands", []), "timed": s.get("timed", []), "base_cvars": cv,
                "variants": {s["look"]: {}}, "quality": "master", "preroll": s.get("preroll", 1.0),
                "notes": s["notes"], "build_commit": BUILD}
        os.makedirs(os.path.dirname(spec_path(sid)), exist_ok=True)
        json.dump(spec, open(spec_path(sid), "w"), indent=1)
    print("%d specs" % len(SHOTS))


def take_path(sid):
    s = SHOTS[sid]
    return os.path.join(ENV["SHOWCASE_TAKES"], s["chapter"], sid, s["look"] + "-" + suffix(sid) + ".mkv")


def render(ids, force=False):   # force: only re-run the proxy step of an existing take
    write()
    for sid in ids:
        out = take_path(sid)
        if os.path.exists(out) and not force:
            print("exists:", out)
        else:
            cmd = [os.path.join(TOOLS, "shoot.py"), "render", spec_path(sid), "--suffix", suffix(sid)]
            t0 = time.time()
            r = subprocess.run(cmd, capture_output=True, text=True, env=ENV)
            print(r.stdout[-600:], r.stderr[-1500:])
            if r.returncode or not os.path.exists(out):
                print("FAILED", sid)
                continue
            print("%s rendered in %.0f s" % (sid, time.time() - t0))
        subprocess.run([os.path.join(TOOLS, "oreview.py"), "take", out, sid + "-" + SUFFIX], env=ENV)


def still(sid, times):
    write()
    subprocess.run([os.path.join(TOOLS, "shoot.py"), "still", spec_path(sid), SHOTS[sid]["look"]] + times, env=ENV)


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[0] == "write":
        write()
    elif a[0] == "still":
        still(a[1], a[2:])
    else:
        render([x for x in a[1:] if not x.startswith("--")], "--force" in a)
