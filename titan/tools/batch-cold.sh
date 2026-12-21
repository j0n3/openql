#!/bin/bash
# cold open captures, one after the other
cd /home/j0n3/showcase
for s in 00b-orbit-ends 00c-orbit-layers 00a-approach 00e-unfreeze; do
  timeout 3600 tools/shoot.py render shots/00-cold/$s.json || echo "FAILED $s"
done
echo BATCH-DONE
