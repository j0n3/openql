"""Clicks on every state change of the three-state flickers in the rough-v4 EDLs."""
import json
E = "/mnt/500ssd/showcase/edit/2u"
def f3(p, n): return [round(p * k, 3) for k in range(1, n)]
def f3s(s, p, pairs): return [round(s + p * k, 3) for k in range(0, 2 * pairs)]
CL = {"03-sprites": {"zoom": f3(0.55, 9), "loupe": f3(0.5, 6)},
      "05-lights": {"flicker": f3(0.75, 6)},
      "06-smoke": {"turb": f3s(0.6, 0.55, 4)},
      "07-screenspace": {"ao": f3(0.55, 9), "taa": f3(0.25, 6), "ssgi": f3(0.55, 9)},
      "11-lava": {"haze": f3s(0.6, 0.55, 4), "caustics": f3s(0.6, 0.55, 4)}}
for ch, clips in CL.items():
    p = f"{E}/{ch}-v4.json"; d = json.load(open(p))
    sfx = [s for s in d.get("sfx", []) if not (s["id"] == "click" and s["clip"] in clips)]
    for name, ts in clips.items():
        out = next(c for c in d["clips"] if c["name"] == name)["out"]
        sfx += [{"id": "click", "clip": name, "at": t, "gain": 0} for t in ts if t < out - 0.05]
    d["sfx"] = sfx; json.dump(d, open(p, "w"), indent=1)
    print(ch, {k: len(v) for k, v in clips.items()})
