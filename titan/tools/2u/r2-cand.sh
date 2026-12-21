#!/bin/bash
cd /home/j0n3/showcase
export SHOWCASE_BUILD=/home/j0n3/showcase/build-next SHOWCASE_GAME_DIR=/home/j0n3/showcase/build-next/build/next/game
export SHOWCASE_HOME=/home/j0n3/showcase/home-seed-clean SHOWCASE_TAKES=/home/j0n3/showcase/overflow-2u/takes
run() { s=$1; shift; echo "=== $(date +%T) $*"; free -g | sed -n 2p; /usr/bin/python3 -I tools/shoot.py render "$@" --suffix $s --codec nvenc-lossless || echo "!!! FAILED $*"; }
for k in a b c; do run next shots/05-lights/05a6-cand-$k.json; done
for k in a b c; do run next shots/06-smoke/06c2-cand-$k.json; run nextb shots/06-smoke/06c2-cand-$k.json --variants turb1; done
echo "=== DONE $(date +%T)"
