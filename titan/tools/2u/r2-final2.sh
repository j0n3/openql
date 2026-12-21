#!/bin/bash
cd /home/j0n3/showcase
export SHOWCASE_HOME=/home/j0n3/showcase/home-seed-clean SHOWCASE_TAKES=/home/j0n3/showcase/overflow-2u/takes
echo "=== $(date +%T)"; SHOWCASE_BUILD=/home/j0n3/showcase/build-next SHOWCASE_GAME_DIR=/home/j0n3/showcase/build-next/build/next/game /usr/bin/python3 -I tools/shoot.py render shots/06-smoke/06c3-smoke-wake.json --variants turb1 --suffix nextb --codec nvenc-lossless || echo "!!! FAILED b"
echo "=== $(date +%T)"; SHOWCASE_BUILD=/home/j0n3/showcase/build-lavaswirl SHOWCASE_GAME_DIR=/home/j0n3/showcase/build-lavaswirl/build/lava/game /usr/bin/python3 -I tools/shoot.py render shots/06-smoke/06c3-smoke-wake-stock.json --codec nvenc-lossless || echo "!!! FAILED stock"
echo "=== DONE $(date +%T)"
