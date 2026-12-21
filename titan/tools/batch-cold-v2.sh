#!/bin/bash
cd /home/j0n3/showcase
for s in 00b-orbit-ends-v2 00e-unfreeze-v2 00a-approach-v2 00c-orbit-layers-v2; do timeout 3600 tools/shoot.py render shots/00-cold/$s.json || echo "FAILED $s"; done
echo BATCH-DONE
