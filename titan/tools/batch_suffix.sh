#!/bin/bash
# batch_suffix.sh SUFFIX spec.json ... : render each spec with --suffix=SUFFIX (new take names, nothing overwritten)
cd /home/j0n3/showcase
suf=$1; shift
for s in "$@"; do timeout 3600 tools/shoot.py render "$s" --suffix="$suf" || echo "FAILED $s"; done
echo BATCH-DONE
