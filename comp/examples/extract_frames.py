#!/usr/bin/env python3
"""Extract frames (3 per device sample at 20 %, 50 %, 85 %; 7 of the chapter) as jpg.

    python3 comp/examples/extract_frames.py OUT_DIR   # reads OUT_DIR/*.mov + chapter_sample.mp4, writes OUT_DIR/frames/
"""
import glob
import json
import os
import subprocess
import sys

out = sys.argv[1]
fr = os.path.join(out, "frames")
os.makedirs(fr, exist_ok=True)
files = sorted(glob.glob(os.path.join(out, "*.mov")) + glob.glob(os.path.join(out, "*.mp4")))
for f in files:
    name = os.path.splitext(os.path.basename(f))[0]
    d = float(json.loads(subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "json", f],
                                        capture_output=True, text=True).stdout)["format"]["duration"])
    pts = [0.20, 0.50, 0.85] if name != "chapter_sample" else [0.08, 0.20, 0.33, 0.45, 0.60, 0.75, 0.92]
    for i, p in enumerate(pts):
        dst = os.path.join(fr, f"{name}_{i + 1}.jpg")
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-ss", f"{d * p:.3f}", "-i", f, "-frames:v", "1",
                        "-vf", "scale=1920:1080:flags=lanczos", "-q:v", "3", dst], check=True)
print(f"{len(files)} files -> {fr}")
