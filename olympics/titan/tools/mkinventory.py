#!/usr/bin/python3 -I
"""mkinventory.py - inventory.json of the delivered takes (one per shot id), from the take jsons, the demo
sidecars (server log + announcer + chat lines, in demo time) and review notes (review_notes.py).

  mkinventory.py            -> olympics/inventory.json + a copy in review/olympics/
"""
import json, os, re, shutil, subprocess, sys, time

TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS)
import specs  # noqa: E402
import shoot  # noqa: E402
import review_notes  # noqa: E402

DEMOS = os.path.join(shoot.BASEQ3, "demos")
OUT = os.path.join(shoot.ROOT, "inventory.json")
REVIEW = "/home/j0n3/showcase/review/olympics"

ANN = {"next_event": "announcer 'Next event:'", "practice": "announcer 'Practice round.'", "three": "announcer 'Three.'",
       "two": "announcer 'Two.'", "one": "announcer 'One.'", "go": "announcer 'Go!'",
       "go last_standing": "announcer 'Go! Last one standing!'", "get_ready": "announcer 'Get ready.'",
       "next_heat": "announcer 'Next heat.'", "final_heat": "announcer 'Final heat.'",
       "thirty_seconds": "announcer 'Thirty seconds left.'", "ten_seconds": "announcer 'Ten seconds left.'",
       "platform_shrinks": "announcer 'The platform is shrinking!'", "time_up": "announcer 'Time's up!'",
       "results": "announcer 'Here are the results.'"}


def moments(demo, start, end, event):
    p = os.path.join(DEMOS, demo + ".json")
    if not os.path.exists(p):
        return []
    d = json.load(open(p))
    out = []
    for x in d["lines"]:
        t, l = x["t"], x["line"]
        if not (start - 0.05 <= t <= end + 0.05):
            continue
        ts = round(t - start, 2)
        m = re.search(r"Olympics: announce (.+)$", l)
        if m:
            what = m.group(1).strip()
            key = what.split(" ev_")[0]
            out.append((ts, ANN.get(what, ANN.get(key, "announcer '%s'" % what))))
            continue
        m = re.search(r"Olympics: (intro|practice|active|podium) (\w+)", l)
        if m:
            out.append((ts, "phase: %s (%s)%s" % (m.group(1), m.group(2), " = GO" if m.group(1) == "active" else "")))
            continue
        m = re.search(r"Olympics: (mark|foul) (\w+) (\w+) (\S+) (.+)$", l)
        if m and m.group(3) == "active":
            out.append((ts, "server: %s %s %s by %s (log time, the result shows on screen a moment later)" % (
                m.group(1), m.group(2), m.group(4), m.group(5))))
            continue
        m = re.search(r"Olympics: out \w+ (\d+) left (.+)$", l)
        if m:
            out.append((ts, "%s is out, %s left" % (m.group(2), m.group(1))))
    # sidecar times are wall-clock based: within ~0.1 s of the demo clock (checked on the HUD banners)
    seen, res = set(), []
    for ts, w in out:
        if (ts, w) not in seen:
            seen.add((ts, w))
            res.append({"t": ts, "what": w})
    return res


def probe(path):
    r = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration:stream=codec_type,width,height,"
                        "r_frame_rate", "-of", "json", path], capture_output=True, text=True)
    j = json.loads(r.stdout)
    v = [s for s in j["streams"] if s["codec_type"] == "video"][0]
    return float(j["format"]["duration"]), v["width"], v["height"], v["r_frame_rate"], any(
        s["codec_type"] == "audio" for s in j["streams"])


def main():
    takes = []
    for sid, s in specs.SHOTS.items():
        note = review_notes.NOTES.get(sid)
        if note is None or note.get("skip"):
            continue
        look = s.get("look", "clean")
        name = look + ("-" + note["suffix"] if note.get("suffix") else "")
        path = os.path.join(shoot.TAKES, s["chapter"], sid, name + ".mkv")
        if not os.path.exists(path):   # the SSD filled up: the last takes went to the 4 TB disk
            path = os.path.join("/home/j0n3/showcase/olympics/takes", s["chapter"], sid, name + ".mkv")
        if not os.path.exists(path):
            print("missing", sid, path)
            continue
        meta = json.load(open(os.path.splitext(path)[0] + ".json"))
        dur, w, h, fr, audio = probe(path)
        start, end = meta["start"], meta["end"]
        rid = sid + ("-" + note["suffix"] if note.get("suffix") else "")
        takes.append({
            "id": sid, "path": path, "duration_s": round(dur, 3), "size": [w, h], "fps": fr, "look": look,
            "has_sound": audio, "codec": "HEVC NVENC constqp 14 (master), yuv420p BT.709" + (", FLAC 48 kHz game sound" if audio else ""),
            "event": s.get("event"), "demo": meta["demo"] + ".dm_91", "demo_range_s": [start, end],
            "demo_path": os.path.join(DEMOS, meta["demo"] + ".dm_91"),
            "camera": meta["spec_content"].get("camera", []) or ["(none: the demo's own first-person view of the followed bot)"],
            "extra_cvars": meta["spec_content"].get("base_cvars", {}), "timed": meta["spec_content"].get("timed", []),
            "what": s.get("notes", ""), "moments": note.get("moments", []) + moments(meta["demo"], start, end, s.get("event")),
            "flaws": note.get("flaws", []), "poster_s": note.get("poster", round(dur / 2, 2)),
            "proxy": "%s/proxies/%s.mp4" % (REVIEW, sid), "sheet": "%s/sheets/%s.jpg" % (REVIEW, sid),
            "proxy_url": "http://titan.local:8765/olympics/proxies/%s.mp4" % sid, "take_name": os.path.basename(path), "review_take_id": rid,
            "sheet_url": "http://titan.local:8765/olympics/sheets/%s.jpg" % sid,
            "build_commit": meta["build"]["commit"], "build_dirty": meta["build"]["dirty"],
            "render_wall_s": meta.get("render_wall_s"), "bytes": os.path.getsize(path), "take_json": os.path.splitext(path)[0] + ".json"})
        takes[-1]["moments"].sort(key=lambda m: m["t"])
    order = lambda x: (x["id"][:2], x["id"])
    takes.sort(key=order)
    inv = {"generated": time.strftime("%Y-%m-%dT%H:%M:%S%z"), "unit": "Titan camera unit",
           "build": "fork-build d99743d9793e6abe9de339580cd20ac13e553297 (/home/j0n3/showcase/build-oly, branch showcase-oly)",
           "map": "oly_stadium.pk3 sha256 0473d7d8273bc513cfd9688547f40d40dd7ab67e62af312afdf484ed4b869f48 (copied from "
                  "~/Games/openql-olympics/home/baseq3, built from d99743d9 per its BUILD.txt)",
           "looks": {"clean": "tools/looks/oly-ultra-clean.json", "hud": "tools/looks/oly-ultra-hud.json"},
           "format": "2560x1440, 60 fps; takes keep the game sound (announcer in English) at 1x",
           "time_note": "moments[].t are seconds from the first frame of the take; server/announcer times come from the "
                        "recording session's log (wall clock, about 0.1 s from the demo clock); the on-screen event follows the "
                        "log line by up to a few frames",
           "not_delivered": review_notes.NOT_DELIVERED, "takes": takes}
    json.dump(inv, open(OUT, "w"), indent=1)
    shutil.copy(OUT, os.path.join(REVIEW, "inventory.json"))
    print("%d takes -> %s" % (len(takes), OUT))


if __name__ == "__main__":
    main()
