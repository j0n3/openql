#!/bin/bash
cd /home/j0n3/showcase
M="aerowalk japanesecastles 6plus purgatory quarantine ra3map13 sinister smash thunderstruck eviscerated"
python3 tools/montage_scout.py shots/09-edgechips/montage-demos.json --n 1 --maps ${M// /,}
python3 - $M <<'PY'
import json, os, sys
md=json.load(open("shots/09-edgechips/montage-demos.json"))
for m in sys.argv[1:]:
    f="home/baseq3/edgechip/%s_cams.txt"%m
    if not os.path.exists(f): print("no cams", m); continue
    L=[l.split() for l in open(f) if len(l.split())>=6]
    picks=[L[int((i+0.25)*len(L)/16)] for i in range(16)]
    cams=["dc move 0 99999 %s,%s,%s %s,%s,%s %s linear %s,%s,0"%(c[0],c[1],c[2],c[0],c[1],c[2],c[5],c[3],c[4]) for c in picks]
    t=round(md[m]["len"]*0.4,1)
    json.dump({"id":"scout-pairs-"+m,"map":m,"demo":md[m]["demo"],"start":t,"end":t+1,"camera":[],"base_cvars":{},
       "variants":{"off":{"r_edgeChip":"0"},"on":{"r_edgeChip":"1"}},"latched":True,"cams":cams},open("shots/09-edgechips/scout-pairs-%s.json"%m,"w"),indent=1)
PY
ok=""; for m in $M; do [ -f shots/09-edgechips/scout-pairs-$m.json ] && ok="$ok $m"; done
tools/scout_pairs.sh $ok
echo SCOUT-DONE
