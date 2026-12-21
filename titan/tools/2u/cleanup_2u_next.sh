#!/bin/bash
# Second unit: delete own superseded three-state files (re-grepped against every EDL first), log to the cleanup TSV.
LOG=/mnt/500ssd/showcase/cleanup-2026-12-21.tsv
EDLS=$(find /home/j0n3/showcase/edit /mnt/500ssd/showcase/edit /home/j0n3/showcase/overflow/edit /home/j0n3/showcase/overflow-2u/edit /home/j0n3/showcase/tmp/kit-git/titan/edit /home/j0n3/showcase/overflow-2u/kit-2u/titan/edit -name '*.json' 2>/dev/null | grep -v chapters.json)
O=/home/j0n3/showcase/overflow-2u; P=/mnt/500ssd/showcase/review-2u/comp
del() { f=$1; why=$2; [ -e "$f" ] || return
  rel=${f#$O/}; base=${f##*/}
  if grep -q -- "$rel\|$base" $EDLS 2>/dev/null; then echo "KEEP (in an EDL): $f"; return; fi
  printf '%s\t%s\t%s\t%s\n' "$f" "$(stat -c %s "$f")" "2u" "$why" >> $LOG; rm -f -- "$f"; echo "deleted $f"; }
R1="2u three-state: comp from b27665d3/3e5b7943 takes, superseded by the -next comp (build-next, both fixes)"
R2="2u three-state: OPENQL/subject take on 3e5b7943 (no edge-chip net fix), superseded by the -next take on build-next"
for f in 03-sprites/03a3-softsprites_flicker3 03-sprites/03b3-softsprites_loupe3 04-grading/04a3-lut_grid4x3; do del $O/comp/$f.mov "$R1"; del $P/$f.mp4 "$R1"; done
del $O/comp/04-grading/04a3-legend.png "$R1 (legend text off-centre)"
for f in 05-lights/05a5-chase-lightfx-3s/off 05-lights/05a5-chase-lightfx-3s/on 11-lava/11d3-caustics-flicker-3s/off 11-lava/11d3-caustics-flicker-3s/on 04-grading/04a-lut-grid-nolut/nolut; do del $O/takes/$f.mkv "$R2"; del $O/takes/$f.json "$R2 (take log)"; done
