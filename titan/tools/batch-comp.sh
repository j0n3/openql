#!/bin/bash
# chapter 09 and cold open pieces with showcomp (pills carry the cvar values of the shot specs)
cd /home/j0n3/showcase
SC=tmp/kit-git/comp/showcomp.py
T=/mnt/500ssd/showcase/takes
C=comp; R=review/comp
run() { name=$1; shift; echo "== $name"; nice timeout 3600 python3 $SC "$@" -o $C/$name.mov --proxy $R/$name.mp4 2>&1 | grep -v "Broken pipe\|Error writing\|Error closing" | tail -2; }
run 09-edgechips/09c-silhouette_wipe wipe $T/09-edgechips/09c-silhouette-wipe/off-take2.mkv $T/09-edgechips/09c-silhouette-wipe/on-take2.mkv --duration 5 --pill "0:r_edgeChip 0 | 1"
run 09-edgechips/09d-corner_loupe loupe $T/09-edgechips/09d-tvzoom-corner/on-take2.mkv --start 1.3 --end 4.0 --mode lens --key "0:1300,980,260,1.0" --key "0.6:1300,980,300,3.5" --key "2.7:1300,980,300,3.5" --pill "0:r_edgeChip 1"
run 09-edgechips/09f-xray_heat heat $T/09-edgechips/09f-xray/tris-off.mkv $T/09-edgechips/09f-xray/tris-on.mkv --gain 4 --duration 5 --pill "0:r_showtris 1" --pill "1:r_edgeChip 0 -> 1"
run 09-edgechips/09g-depth_grid grid $T/09-edgechips/09g-grid/chip1.mkv $T/09-edgechips/09g-grid/chip2.mkv $T/09-edgechips/09g-grid/depth3.mkv --cols 3 --duration 4 --labels "r_edgeChip=1,r_edgeChip=2,r_edgeChipDepth=3"
run 09-edgechips/09m-montage_counter counter --clip $T/09-edgechips/09m-montage-cut/cut.mkv --from 0 --to 171 --label "maps" --sub "0 holes" --duration 6
run 09-edgechips/09z-cost_footer footer --clip $T/09-edgechips/09a-drone-ledge/on.mkv --start 3 --end 6 --cost "+0.6 to 1.7 ms/frame (RTX 4070, 1440p)" --default off --mode latched --note "built at map load"
run 09-edgechips/09-card card --pr 9 --title "Edge chips" --stats "+9,477 lines · 1 file" --cvars r_edgeChip r_edgeChipDepth r_edgeChipCurves r_edgeChipDistance --note "deps: none · off by default" --duration 3
run 00-cold/00d-full_heat heat $T/00-cold/00b-orbit-ends/L0-stock.mkv $T/00-cold/00b-orbit-ends/L9-grade.mkv --start 14 --end 16 --gain 3 --duration 2
echo COMP-DONE
