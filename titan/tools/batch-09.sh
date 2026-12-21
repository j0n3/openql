#!/bin/bash
cd /home/j0n3/showcase
for s in "$@"; do timeout 3600 tools/shoot.py render shots/09-edgechips/$s.json || echo "FAILED $s"; done
echo BATCH-DONE
