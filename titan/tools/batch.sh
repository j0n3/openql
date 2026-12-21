#!/bin/bash
# batch.sh shots/<dir>/<spec>.json ... : render each spec in turn (the GPU lock serialises with other units)
cd /home/j0n3/showcase
for s in "$@"; do timeout 3600 tools/shoot.py render "$s" || echo "FAILED $s"; done
echo BATCH-DONE
