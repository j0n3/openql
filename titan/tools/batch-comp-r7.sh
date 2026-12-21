#!/bin/bash
# chapters 12/13 comps from the r7 takes (home-clean capture home); masters to the SSD, proxies to review/comp
cd /home/j0n3/showcase
export PYTHONDONTWRITEBYTECODE=1
SC=tmp/kit-git/comp/showcomp.py
T=/mnt/500ssd/showcase/takes
O=/mnt/500ssd/showcase/comp
run() { name=$1; shift; mkdir -p "$(dirname $O/$name)" "$(dirname review/comp/$name)"; nice timeout 3600 python3 $SC "$@" -o $O/$name-r7.mov --proxy review/comp/$name-r7.mp4 2>&1 | tr '\r' '\n' | grep "frames in" | sed "s|^|$name: |"; }
run 12-blood/12a2-railkill_freeze pill $T/12-blood/12a2-railkill-freeze/on--r7.mkv --start 0 --end 6 --pill "0:cg_goreQuality 2"
sp=(); for k in 0 1 2 3 4; do sp+=(--pill "$(python3 -c "print('%.1f'%(0.8*$k))"):r_ssr $((k%2))"); done
run 12-blood/12b2-ssr_flicker pill $T/12-blood/12b2-ssr-flick/flick--r7.mkv --duration 4 "${sp[@]}"
run 12-blood/12c-wet_timelapse pill $T/12-blood/12c-wet-timelapse/on--r7.mkv --start 0.5 --end 3.0 --pill "0:time-lapse 8x" --pill "0.6:cg_goreMarkTime 20000"
run 13-weapons/13a-rails_grid grid $T/13-weapons/13a-rails/rs{1,2,3,4,5,6}--r7.mkv --cols 3 --duration 1.5 --no-intro --labels "cg_railStyle=1 Beam,cg_railStyle=2 Spiral,cg_railStyle=3 Hypersonic,cg_railStyle=4 Quantum Spiral,cg_railStyle=5 Frozen Lightning,cg_railStyle=6 Reality Tear"
names=("Quake Live" "QuakeWorld" "Team Arena" "Thin" "Wide" "Transparent" "OSP 1" "OSP 2" "OSP 3" "OSP 4" "OSP 5" "OSP 6" "OSP 7" "OSP 8" "Arc Storm" "Plasma Jet" "Tesla Helix" "Ion Beam" "Stepped Leader" "Lumen Beam" "Neon Filament")
lp=(); for k in $(seq 0 20); do lp+=(--pill "$(python3 -c "print('%.2f'%(0.4*$k))"):cg_lightningStyle $((k+1)) · ${names[$k]}"); done
run 13-weapons/13b2-lg_catalogue pill $T/13-weapons/13b2-lg-catalogue-ride/on--r7.mkv --duration 8.4 "${lp[@]}"
n=("No trail" "Particle trails" "Goo" "Star" "Electric jelly" "Mercury" "Void"); pp=(); for k in 0 1 2 3 4 5 6; do pp+=(--pill "$(python3 -c "print(round(0.05+0.785*$k,3))"):cg_plasmaStyle $((k+1)) · ${n[$k]}"); done
run 13-weapons/13c1-plasma_pills pill $T/13-weapons/13c1-plasma/on--r7.mkv --duration 5.7 "${pp[@]}"
g=("Stock" "Plasma Saw" "Arc Disc" "Inferno"); gp=(); for k in 0 1 2 3; do gp+=(--pill "$(python3 -c "print(round(0.05/0.35+1.0571*$k,3))"):cg_gauntletStyle $k · ${g[$k]}"); done
run 13-weapons/13c2-gauntlet_pills pill $T/13-weapons/13c2-gauntlet/on--r7.mkv --duration 4.43 "${gp[@]}"
run 13-weapons/13e-shockwave_split grid $T/13-weapons/13e-shockwave/sw0--r7.mkv $T/13-weapons/13e-shockwave/sw1--r7.mkv --cols 2 --duration 2.6 --labels "r_shockwave=0,r_shockwave=1"
echo COMP-DONE
