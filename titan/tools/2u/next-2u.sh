#!/bin/bash
# Second unit, three-state round: OPENQL / subject takes on build-next
# (3e5b7943 lava fix + 2358b389 = cherry-pick of 19a6012 edge-chip net fix), com_seed 1 via home-seed-clean.
cd /home/j0n3/showcase
export SHOWCASE_BUILD=/home/j0n3/showcase/build-next
export SHOWCASE_GAME_DIR=/home/j0n3/showcase/build-next/build/next/game
export SHOWCASE_HOME=/home/j0n3/showcase/home-seed-clean
export SHOWCASE_TAKES=/home/j0n3/showcase/overflow-2u/takes
run() { echo "=== $(date +%T) $*"; free -g | sed -n 2p; /usr/bin/python3 -I tools/shoot.py render "$@" --suffix next --codec nvenc-lossless || echo "!!! FAILED $*"; }
run shots/03-sprites/03a2-softsprites-toggle.json
run shots/04-grading/04a-lut-grid-nolut.json
run shots/04-grading/04a-lut-grid.json
run shots/05-lights/05a5-chase-lightfx-3s.json
run shots/05-lights/05c4-freeze-volumetric-clean.json
run shots/06-smoke/06b3-smoke-cold.json
run shots/06-smoke/06c-turbulence-flicker-clean.json
run shots/07-screenspace/07a2-ao-contact-clean.json --variants off,on
run shots/07-screenspace/07d-taa-pan-clean.json
run shots/07-screenspace/07e-ssgi-rack-clean.json
run shots/11-lava/11d3-caustics-flicker-3s.json
echo "=== DONE $(date +%T)"
