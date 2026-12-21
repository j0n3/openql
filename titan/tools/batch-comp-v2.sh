#!/bin/bash
# chapter 09 pieces, retake 2 (showcase-v2 look, clean architecture)
cd /home/j0n3/showcase
SC=tmp/kit-git/comp/showcomp.py
T=/mnt/500ssd/showcase/takes/09-edgechips
run() { name=$1; shift; echo "== $name"; nice timeout 3600 python3 $SC "$@" -o comp/$name.mov --proxy review/comp/$name.mp4 2>&1 | grep "frames in"; }
run 09-edgechips/09b2-ledge_flicker flicker $T/09b2-ledge-flicker/off.mkv $T/09b2-ledge-flicker/on.mkv --period 0.8 --cycles 3 --pill "0:r_edgeChip 0" --pill "0.8:r_edgeChip 1" --pill "1.6:r_edgeChip 0" --pill "2.4:r_edgeChip 1" --pill "3.2:r_edgeChip 0" --pill "4.0:r_edgeChip 1"
run 09-edgechips/09b2-ledge_heat heat $T/09b2-ledge-flicker/off.mkv $T/09b2-ledge-flicker/on.mkv --gain 6 --duration 5 --pill "0:r_edgeChip 0 -> 1"
run 09-edgechips/09c2-silhouette_wipe wipe $T/09c2-silhouette-wipe/off.mkv $T/09c2-silhouette-wipe/on.mkv --duration 5 --pill "0:r_edgeChip 0 | 1"
run 09-edgechips/09d2-corner_loupe loupe $T/09d2-tvzoom-corner/on.mkv --start 1.3 --end 4.0 --mode lens --key "0:1280,720,240,1.0" --key "0.6:1280,720,300,2.5" --key "2.7:1280,720,300,2.5" --pill "0:r_edgeChip 1"
run 09-edgechips/09g2-depth_grid grid $T/09g2-grid-edge/chip1.mkv $T/09g2-grid-edge/chip2.mkv $T/09g2-grid-edge/depth3.mkv --cols 3 --duration 4 --labels "r_edgeChip=1,r_edgeChip=2,r_edgeChipDepth=3"
run 09-edgechips/09m2-montage_counter counter --clip $T/09m2-montage-cut/cut.mkv --from 0 --to 171 --label "maps" --sub "0 holes" --duration 6
run 09-edgechips/09z2-cost_footer footer --clip $T/09c2-silhouette-wipe/on.mkv --start 1 --end 4 --cost "+0.6 to 1.7 ms/frame (RTX 4070, 1440p)" --default off --mode latched --note "built at map load"
echo COMP-DONE
