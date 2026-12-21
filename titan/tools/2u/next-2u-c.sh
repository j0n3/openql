#!/bin/bash
# part c: 05c5 static-camera volumetric toggle on build-next (measures the 05c subject step; the 05c4 ramp take orbits)
while kill -0 967802 2>/dev/null; do sleep 20; done
cd /home/j0n3/showcase
export SHOWCASE_BUILD=/home/j0n3/showcase/build-next SHOWCASE_GAME_DIR=/home/j0n3/showcase/build-next/build/next/game
export SHOWCASE_HOME=/home/j0n3/showcase/home-seed-clean SHOWCASE_TAKES=/home/j0n3/showcase/overflow-2u/takes
echo "=== $(date +%T)"; free -g | sed -n 2p
/usr/bin/python3 -I tools/shoot.py render shots/05-lights/05c5-volumetric-toggle-clean.json --suffix next --codec nvenc-lossless || echo "!!! FAILED"
echo "=== DONE $(date +%T)"
