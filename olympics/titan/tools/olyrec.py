#!/usr/bin/python3 -I
"""olyrec.py - record Olympics demos in a running olyctl session (headless local listen server).

  olyrec.py <tag> <plan.json> [segment-demo-name ...]

The session (olyctl.py serve <tag> ...) must be up with the map loaded. Plan:
{
 "bots": [["sarge", 5], ...],                 added once if not in the game yet (by name)
 "cvars": {"oly_introTime": "6", ...},         set once
 "segments": [
  {"demo": "oly-longjump-a", "event": "longjump", "follow": "Sarge" | null (free spectator),
   "intro": 6, "practice": 8, "round": 60, "podium": 6,        phase lengths (oly_*Time cvars) for this event
   "cvars": {...},                                              extra cvars just before the event
   "until": {"marks": 3, "who": "Sarge"} | {"seconds": 40},   when to end the competition (oly_next) ...
   "max_active": 90,                                            ... or after this many seconds of competition
   "scores": [[5, 6]],                                          +scores at s after GO for d s (TAB board)
   "commands": [[s, "cmd"], ...],                               console commands at s after GO
   "skip_practice": false                                       oly_next at the start of practice
  }]
}
Each segment: follow (or free spectator), record, oly_event, wait for the phases (server log lines
"Olympics: intro|practice|active|podium <event>"), end the competition when "until" holds, let the podium
play, stoprecord. Writes demos/<demo>.json: every server-log/console line with its demo time (seconds since
the "recording to" line; the demo clock starts with the first recorded snapshot, within ~0.1 s).
"""
import json, os, re, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import olyctl  # noqa: E402
import shoot  # noqa: E402

TS = re.compile(r"^\[t=([\d.]+)\] (.*)$")


def lines_since(tag, n):
    t = olyctl.text(tag)
    out = []
    for l in t[n:].splitlines():
        m = TS.match(l)
        if m:
            out.append((float(m.group(1)), re.sub(r"\^[0-9a-zA-Z]", "", m.group(2))))
    return out


def wait_for(tag, n, rx, timeout, count=1):
    end = time.time() + timeout
    while time.time() < end:
        hits = [x for x in lines_since(tag, n) if re.search(rx, x[1])]
        if len(hits) >= count:
            return hits[count - 1]
        time.sleep(0.1)
    return None


def run_segment(tag, seg, global_cvars):
    ev = seg["event"]
    demo = seg["demo"]
    if os.path.exists(os.path.join(shoot.BASEQ3, "demos", demo + ".dm_91")):
        print("SKIP: %s.dm_91 exists (demos are never overwritten)" % demo)
        return None
    send = lambda *c: olyctl.send(tag, list(c))
    cv = {"oly_introTime": seg.get("intro", 6), "oly_practiceTime": seg.get("practice", 8),
          "oly_roundTime": seg.get("round", 60), "oly_podiumTime": seg.get("podium", 6)}
    cv.update(seg.get("cvars", {}))
    send(*['set %s "%s"' % (k, v) for k, v in cv.items()])
    # park the round: switch to the event first so the bots are in place, then restart it under the recording
    n0 = len(olyctl.text(tag))
    if seg.get("follow"):
        send("follow " + seg["follow"])
    else:
        send("follow -1", "team s")
    time.sleep(0.5)
    n = len(olyctl.text(tag))
    send("record " + demo)
    rec = wait_for(tag, n, r"recording to demos/" + re.escape(demo), 10)
    if not rec:
        raise SystemExit("record did not start: " + demo)
    t_rec = rec[0]
    time.sleep(0.3)
    send("oly_event " + ev)
    if seg.get("follow"):
        time.sleep(1.0)
        send("follow " + seg["follow"])  # again: the event start respawns everybody
    intro = wait_for(tag, n, r"Olympics: intro %s\b" % ev, 20)
    pr = wait_for(tag, n, r"Olympics: practice %s\b" % ev, cv["oly_introTime"] + 20) if float(cv["oly_practiceTime"]) > 0 else None
    if pr and seg.get("skip_practice"):
        send("oly_next")
    act = wait_for(tag, n, r"Olympics: active %s\b" % ev, float(cv["oly_practiceTime"]) + float(cv["oly_introTime"]) + 30)
    if not act:
        send("stoprecord")
        raise SystemExit("no competition for " + ev)
    t_go = act[0]
    timed = sorted([(float(s), "+scores") for s, d in seg.get("scores", [])] +
                   [(float(s) + float(d), "-scores") for s, d in seg.get("scores", [])] +
                   [(float(s), c) for s, c in seg.get("commands", [])])
    until = seg.get("until", {"seconds": 30})
    max_active = float(seg.get("max_active", 120))
    ended_by = None
    while True:
        now = time.time() - (olyctl_t0(tag))
        el = now - t_go
        while timed and timed[0][0] <= el:
            send(timed.pop(0)[1])
        got = lines_since(tag, n)
        if any(re.search(r"Olympics: podium %s\b" % ev, x[1]) for x in got):
            ended_by = "round over"
            break
        if "marks" in until:
            who = until.get("who")
            marks = [x for x in got if re.search(r"GLOG.*Olympics: mark %s active " % ev, x[1]) and
                     (not who or x[1].rstrip().endswith(" " + who))]
            # timed courses log no mark line: their result is a chat line "Sarge  20.593 s" (no "(practice)")
            if not marks and who:
                marks = [x for x in got if x[0] > t_go and re.match(r"%s\s{2}\d" % re.escape(who), x[1])
                         and "practice" not in x[1]]
            if len(marks) >= int(until["marks"]) and el > float(until.get("min_seconds", 0)):
                time.sleep(float(until.get("tail", 2.0)))
                ended_by = "marks"
        if "seconds" in until and el >= float(until["seconds"]):
            ended_by = "seconds"
        if el >= max_active:
            ended_by = "max_active"
        if ended_by:
            break
        time.sleep(0.1)
    while timed:
        send(timed.pop(0)[1])
    if ended_by != "round over":
        send("oly_next")
    pod = wait_for(tag, n, r"Olympics: podium %s\b" % ev, 30)
    time.sleep(float(cv["oly_podiumTime"]) + float(seg.get("after_podium", 0.5)))
    send("stoprecord")
    time.sleep(0.5)
    got = lines_since(tag, n)
    ev_lines = [{"t": round(t - t_rec, 3), "line": l} for t, l in got
                if not l.startswith("MARK_") and l.strip() and not l.startswith("]")]
    side = {"demo": demo + ".dm_91", "event": ev, "follow": seg.get("follow"), "segment": seg,
            "cvars_set": cv, "global_cvars": global_cvars, "build": shoot.build_commit(),
            "record_wall_t": t_rec, "demo_time_of": {
                "intro": round(intro[0] - t_rec, 3) if intro else None,
                "practice": round(pr[0] - t_rec, 3) if pr else None,
                "active": round(t_go - t_rec, 3), "podium": round(pod[0] - t_rec, 3) if pod else None},
            "competition_ended_by": ended_by,
            "marks": [x for x in ev_lines if re.search(r"Olympics: (mark|foul|out|record|takeoff)", x["line"]) or
                      re.match(r"\S+\s{2}(\d|foul)", x["line"]) or "results for" in x["line"] or
                      re.match(r"\s+\d\. ", x["line"])],
            "lines": ev_lines}
    out = os.path.join(shoot.BASEQ3, "demos", demo + ".json")
    json.dump(side, open(out, "w"), indent=1)
    print("%s: active at %.2f, podium at %s, ended by %s, %d mark/foul lines -> %s" % (
        demo, side["demo_time_of"]["active"], side["demo_time_of"]["podium"], ended_by, len(side["marks"]), out))
    for m in side["marks"]:
        print("   %7.2f  %s" % (m["t"], m["line"][:140]))
    return side


_T0 = {}


def olyctl_t0(tag):
    """wall time of the session's t=0 (from the log's first line and its file creation)."""
    if tag not in _T0:
        # olyctl writes [t=...] relative to its own start; recover it from the newest line
        t = olyctl.text(tag)
        last = [l for l in t.splitlines() if TS.match(l)][-1]
        _T0[tag] = time.time() - float(TS.match(last).group(1))
        # refine: ask for a fresh line and use its stamp
        n = len(olyctl.text(tag))
        olyctl.send(tag, ["echo t0probe"])
        hit = wait_for(tag, n, r"^t0probe", 5)
        if hit:
            _T0[tag] = time.time() - hit[0]
    return _T0[tag]


def main():
    tag, plan_p = sys.argv[1], sys.argv[2]
    only = set(sys.argv[3:])
    plan = json.load(open(plan_p))
    send = lambda *c: olyctl.send(tag, list(c))
    send(*['set %s "%s"' % (k, v) for k, v in plan.get("cvars", {}).items()])
    have = olyctl.send(tag, ["players"]) if False else ""
    for name, skill in plan.get("bots", []):
        st = olyctl.text(tag)
        if re.search(r"loaded %s from bots/" % re.escape(name.capitalize()), st, re.I):
            continue
        send("addbot %s %s" % (name, skill))
        time.sleep(0.5)
    time.sleep(2)
    olyctl_t0(tag)
    for seg in plan["segments"]:
        if only and seg["demo"] not in only:
            continue
        run_segment(tag, seg, plan.get("cvars", {}))


if __name__ == "__main__":
    main()
