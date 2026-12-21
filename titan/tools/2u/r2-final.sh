#!/bin/bash
cd /home/j0n3/showcase
export SHOWCASE_HOME=/home/j0n3/showcase/home-seed-clean SHOWCASE_TAKES=/home/j0n3/showcase/overflow-2u/takes
nx() { SHOWCASE_BUILD=/home/j0n3/showcase/build-next SHOWCASE_GAME_DIR=/home/j0n3/showcase/build-next/build/next/game "$@"; }
lv() { SHOWCASE_BUILD=/home/j0n3/showcase/build-lavaswirl SHOWCASE_GAME_DIR=/home/j0n3/showcase/build-lavaswirl/build/lava/game "$@"; }
run() { echo "=== $(date +%T) $*"; free -g | sed -n 2p; "$@" --codec nvenc-lossless || echo "!!! FAILED $*"; }
S="/usr/bin/python3 -I tools/shoot.py render"
run nx $S shots/05-lights/05a6-lightfx-hook.json --suffix next
run nx $S shots/05-lights/05a6-lightfx-hook.json --variants on --suffix nextb
run lv $S shots/05-lights/05a6-lightfx-hook-stock.json
run nx $S shots/06-smoke/06c3-smoke-wake.json --suffix next
run nx $S shots/06-smoke/06c3-smoke-wake.json --variants turb1 --suffix nextb
run lv $S shots/06-smoke/06c3-smoke-wake-stock.json
echo "=== DONE $(date +%T)"
