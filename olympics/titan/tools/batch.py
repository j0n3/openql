#!/usr/bin/python3 -I
"""batch.py - write the shot specs from specs.py, render takes, make proxies and sheets.

  batch.py write                         specs.py -> shots/<chapter>/<id>.json
  batch.py render <id> [<id> ...] [--suffix v2] [--force]   render (skips existing takes) + proxy + sheet
"""
import json, os, subprocess, sys, time

TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS)
import specs  # noqa: E402
import shoot  # noqa: E402

SHOTS = os.path.join(shoot.ROOT, "shots")


def spec_path(sid):
    s = specs.SHOTS[sid]
    return os.path.join(SHOTS, s["chapter"], sid + ".json")


def write():
    for sid, s in specs.SHOTS.items():
        look = s.get("look", "clean")
        cv = dict(specs.BASE.get(look, {}))
        cv.update(s.get("cvars", {}))
        spec = {"id": sid, "chapter": s["chapter"], "event": s.get("event"), "demo": s["demo"],
                "start": s["start"], "end": s["end"], "look": "oly-ultra-" + look,
                "camera": s.get("camera", []), "commands": s.get("commands", []), "timed": s.get("timed", []),
                "base_cvars": cv, "variants": {look: {}}, "quality": "master",
                "preroll": s.get("preroll", round(min(1.0, max(0.0, s["start"] - 0.5)), 2)), "notes": s.get("notes", ""),
                "build_commit": "d99743d9793e6abe9de339580cd20ac13e553297"}
        if s.get("timescale"):
            spec["timescale"] = s["timescale"]
        os.makedirs(os.path.dirname(spec_path(sid)), exist_ok=True)
        json.dump(spec, open(spec_path(sid), "w"), indent=1)
    print("%d specs" % len(specs.SHOTS))


def take_path(sid, suffix=""):
    s = specs.SHOTS[sid]
    look = s.get("look", "clean")
    return os.path.join(shoot.TAKES, s["chapter"], sid, look + ("-" + suffix if suffix else "") + ".mkv")


def render(ids, suffix="", force=False):
    write()
    for sid in ids:
        out = take_path(sid, suffix)
        if os.path.exists(out) and not force:
            print("exists:", out)
        else:
            cmd = [os.path.join(TOOLS, "shoot.py"), "render", spec_path(sid)]
            if suffix:
                cmd += ["--suffix", suffix]
            if force:
                cmd += ["--force"]
            t0 = time.time()
            r = subprocess.run(cmd, capture_output=True, text=True)
            print(r.stdout[-600:], r.stderr[-1500:])
            if r.returncode or not os.path.exists(out):
                print("FAILED", sid)
                continue
            print("%s rendered in %.0f s" % (sid, time.time() - t0))
        rid = sid + ("-" + suffix if suffix else "")
        subprocess.run([os.path.join(TOOLS, "oreview.py"), "take", out, rid])


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[0] == "write":
        write()
    else:
        suffix, force, ids = "", False, []
        i = 1
        while i < len(a):
            if a[i] == "--suffix":
                suffix = a[i + 1]; i += 2; continue
            if a[i] == "--force":
                force = True
            else:
                ids.append(a[i])
            i += 1
        render(ids, suffix, force)
