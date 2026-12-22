#!/bin/bash
# cold open v4 (second unit): entry FP (lowest, stock), lowest orbit, launch-to-launch repeats of the 00b3 orbit (floor + TAA history)
cd /home/j0n3/showcase
export SHOWCASE_HOME=/home/j0n3/showcase/home-seed-clean SHOWCASE_TAKES=/home/j0n3/showcase/overflow-2u/takes
export SHOWCASE_BUILD=/home/j0n3/showcase/build-next SHOWCASE_GAME_DIR=/home/j0n3/showcase/build-next/build/next/game
run() { echo "=== $(date +%T) $*"; free -g | sed -n 2p; df -h /home | tail -1; /usr/bin/python3 -I tools/shoot.py render "$@" || echo "!!! FAILED $*"; }
run shots/00-cold/00f-entry-lowest.json --suffix next
run shots/00-cold/00f-entry-stock.json --suffix next
run shots/00-cold/00f-orbit-lowest.json --suffix next
run shots/00-cold/00b3-orbit-layers-3s.json --variants L9-grade,L1-lava,base --suffix nextb
echo "=== DONE $(date +%T)"
