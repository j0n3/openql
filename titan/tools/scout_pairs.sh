#!/bin/bash
# off/on stills of the sweep cameras listed in a scout-pairs spec ("cams")
cd /home/j0n3/showcase
for m in "$@"; do
  spec=shots/09-edgechips/scout-pairs-$m.json
  t=$(python3 -c "import json;print(json.load(open('$spec'))['start'])")
  args=(); while IFS= read -r c; do args+=(--cam "$c"); done < <(python3 -c "import json;print('\n'.join(json.load(open('$spec'))['cams']))")
  for v in off on; do timeout 1800 tools/shoot.py still $spec $v $t "${args[@]}" > /dev/null 2>&1 || echo "FAILED $m $v"; done
  echo "done $m"
done
