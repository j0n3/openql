#!/usr/bin/env python3
"""scout_12.py - low-camera stills around ground rail kills (chapter 12 candidates)."""
import json, math, os, subprocess, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
C = [("blackcathedral", "CA-j0n3-blackcathedral-2026_11_03-18_00_36", 713.85, (812, 270, 88)),
     ("eviscerated", "CA-j0n3-eviscerated-2026_07_24-02_11_57", 301.8, (-326, -225, -231)),
     ("asylum", "CA-j0n3-asylum-2026_11_27-01_32_16", 503.8, (-499, 18, 280)),
     ("hiddenfortress", "CA-j0n3-hiddenfortress-2026_12_01-01_03_47", 505.325, (250, -75, 408)),
     ("overkill", "CA-overkill-2026_12_07-18_35_07", 81.825, (619, -50, 280)),
     ("japanesecastles", "CTF-j0n3-japanesecastles-2025_10_10-23_55_25", 882.725, (554, -194, -167)),
     ("purgatory", "CA-purgatory-2026_07_23-01_29_42", 356.2, (1206, 1924, 88))]
for m, demo, t, o in C:
    sid = f"scout-railkill-{m}"
    spec = {"id": sid, "map": m, "demo": f"steam/{demo}.dm_91", "start": t, "end": t + 3, "timescale": 1.0,
            "camera": [], "base_cvars": {}, "variants": {"on": {}}, "latched": True, "quality": "master",
            "notes": f"chapter 12 scout: ground rail kill at {t} by the demo player; low cameras around the victim."}
    p = os.path.join(ROOT, "shots", "12-blood", sid + ".json")
    json.dump(spec, open(p, "w"), indent=1)
    floor = o[2] - 24
    cams = []
    for yaw in (0, 90, 180, 270):
        y = math.radians(yaw)
        cx, cy, cz = o[0] + 150 * math.cos(y), o[1] + 150 * math.sin(y), floor + 14
        vy = math.degrees(math.atan2(o[1] - cy, o[0] - cx))
        cams += ["--cam", f"dc move 0 99999 {cx:.0f},{cy:.0f},{cz:.0f} {cx:.0f},{cy:.0f},{cz:.0f} 75 linear -6,{vy:.1f},0"]
    r = subprocess.run(["timeout", "1800", os.path.join(ROOT, "tools", "shoot.py"), "still", p, "on",
                        f"{t + 0.12:.3f}", f"{t + 2.5:.3f}", *cams])
    print("done", m, r.returncode, flush=True)
print("SCOUT12-DONE")
