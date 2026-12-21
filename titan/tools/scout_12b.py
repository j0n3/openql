#!/usr/bin/env python3
"""scout_12b.py - low cameras around ground rail kills in the okremix corridor (polished, reflective floor)."""
import json, math, os, subprocess
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
C = [("okremix-a", "CA-j0n3-okremix-2025_05_16-19_27_28", 281.2, (-343, 2186, 796)),
     ("okremix-b", "CA-j0n3-okremix-2025_05_16-19_27_28", 153.1, (-313, 2131, 798)),
     ("okremix-c", "CA-j0n3-okremix-2025_12_18-20_26_32", 391.85, (-372, 2360, 796)),
     ("okremix-d", "CA-okremix-2026_11_18-17_11_48", 285.65, (-216, 2287, 796))]
for m, demo, t, o in C:
    sid = f"scout-railkill-{m}"
    spec = {"id": sid, "map": "okremix", "demo": f"steam/{demo}.dm_91", "start": t, "end": t + 4, "timescale": 1.0,
            "camera": [], "base_cvars": {}, "variants": {"on": {}}, "latched": True, "quality": "master",
            "notes": f"chapter 12 scout: ground rail kill at {t} on the polished okremix corridor floor; low cameras."}
    p = os.path.join(ROOT, "shots", "12-blood", sid + ".json")
    json.dump(spec, open(p, "w"), indent=1)
    floor = o[2] - 24
    cams = []
    for yaw in (90, 270, 45, 225):
        y = math.radians(yaw)
        cx, cy, cz = o[0] + 130 * math.cos(y), o[1] + 130 * math.sin(y), floor + 12
        vy = math.degrees(math.atan2(o[1] - cy, o[0] - cx))
        cams += ["--cam", f"dc move 0 99999 {cx:.0f},{cy:.0f},{cz:.0f} {cx:.0f},{cy:.0f},{cz:.0f} 75 linear 0,{vy:.1f},0"]
    r = subprocess.run(["timeout", "1800", os.path.join(ROOT, "tools", "shoot.py"), "still", p, "on",
                        f"{t + 0.12:.3f}", f"{t + 3.0:.3f}", *cams])
    print("done", m, r.returncode, flush=True)
print("SCOUT12B-DONE")
