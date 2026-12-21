#!/usr/bin/env python3
"""sheet.py OUT COLS FILE@T[:label] ... - contact sheet of single frames (640 px wide each)."""
import subprocess, sys
out, cols, items = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
ins, fc = [], []
for i, it in enumerate(items):
    path, _, rest = it.rpartition("@")
    t, _, lab = rest.partition(":")
    still = path.lower().endswith((".jpg", ".jpeg", ".png"))
    ins += (["-i", path] if still else ["-ss", t, "-i", path])
    f = f"[{i}:v]" + ("" if still else "trim=end_frame=1,") + "scale=640:360"
    if lab:
        lab = lab.replace("'", "").replace(":", " ")
        f += f",drawtext=text='{lab}':x=6:y=6:fontsize=20:fontcolor=0xc0ff21:box=1:boxcolor=black@0.6:boxborderw=4"
    fc.append(f + f"[v{i}]")
n = len(items)
while n % cols:
    fc.append(f"color=black:s=640x360:d=1[v{n}]")
    n += 1
fc.append("".join(f"[v{i}]" for i in range(n)) + f"xstack=inputs={n}:layout=" +
          "|".join(f"{(i % cols) * 640}_{(i // cols) * 360}" for i in range(n)) + "[o]")
subprocess.run(["ffmpeg", "-v", "error", "-y", *ins, "-filter_complex", ";".join(fc), "-map", "[o]",
                "-frames:v", "1", "-q:v", "3", out], check=True)
print(out)
