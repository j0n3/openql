#!/bin/bash
# Second unit, three-state round, part b (after next-2u.sh): 03a zoom pair, 07a2b AO-only off state,
# and a launch-to-launch repeat ("nextb") of each subject-on variant for the noise floor. build-next, com_seed 1.
while kill -0 962981 2>/dev/null; do sleep 20; done
cd /home/j0n3/showcase
export SHOWCASE_BUILD=/home/j0n3/showcase/build-next
export SHOWCASE_GAME_DIR=/home/j0n3/showcase/build-next/build/next/game
export SHOWCASE_HOME=/home/j0n3/showcase/home-seed-clean
export SHOWCASE_TAKES=/home/j0n3/showcase/overflow-2u/takes
run() { s=$1; shift; echo "=== $(date +%T) $*"; free -g | sed -n 2p; /usr/bin/python3 -I tools/shoot.py render "$@" --suffix $s --codec nvenc-lossless || echo "!!! FAILED $*"; }
run next shots/03-sprites/03a-softsprites-zoom.json --variants ss0,ss1
run next shots/07-screenspace/07a2b-ao-contact-split-clean.json --variants noao
run nextb shots/03-sprites/03a-softsprites-zoom.json --variants ss1
run nextb shots/04-grading/04a-lut-grid-nolut.json
run nextb shots/05-lights/05a5-chase-lightfx-3s.json --variants on
run nextb shots/05-lights/05c4-freeze-volumetric-clean.json
run nextb shots/06-smoke/06b3-smoke-cold.json --variants s1
run nextb shots/06-smoke/06c-turbulence-flicker-clean.json --variants turb1
run nextb shots/07-screenspace/07a2-ao-contact-clean.json --variants on
run nextb shots/07-screenspace/07d-taa-pan-clean.json --variants taa1
run nextb shots/07-screenspace/07e-ssgi-rack-clean.json --variants ssgi1
run nextb shots/11-lava/11d3-caustics-flicker-3s.json --variants on
echo "=== DONE $(date +%T)"
