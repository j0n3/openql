#!/bin/sh
# Builds oly_stadium.pk3: generates the .map, compiles it with q3map2 and
# packs the BSP with its Olympics station file.
#   Q3MAP2=/path/to/q3map2 QL_BASEPATH=/path/with/baseq3 ./build_stadium.sh [outdir]
# Without Q3MAP2 it takes q3map2 from the PATH, else the one in
# netradiant-custom ($HOME/src/other/netradiant-custom/install/q3map2).
#
# Threads (O-41): on Linux q3map2 runs with one thread per CPU (nproc). On
# macOS it runs single threaded: with -threads 2 or more its vis and light
# crash with a bus error, although this q3map2 already asks for 8 MB thread
# stacks (it has no -stacksize option to raise that). Q3MAP2_THREADS=N
# overrides both. mbspc runs single threaded everywhere (its own source says
# threads do not help it); BSPC_THREADS=N overrides that.
# OLY_VIS=fast runs vis -fast (crude, more is drawn). Since O-41 the full vis
# takes about a second, so check.sh and the install build both run it.
#
# Bots need maps/oly_stadium.aas. With a bspc (BSPC=/path, or mbspc or bspc
# on the PATH, or netradiant-custom's install/mbspc) the script runs -bsp2aas
# and packs the .aas; without one it warns and builds the pk3 without bots.
# BSPC=none skips it.
# We use mbspc from netradiant-custom (reads Quake Live BSP 47):
#   https://github.com/Garux/netradiant-custom, commit 8216133 (tools/mbspc)
#   make binaries-mbspc            -> install/mbspc
# On Apple silicon its q_platform.h knows no arm64, so pass the arch:
#   make binaries-mbspc CPPFLAGS='-DARCH_STRING=\"arm64\" -DQ3_LITTLE_ENDIAN'
# On Linux (Titan, Fedora) both tools build without Qt or a system assimp:
#   make -j16 DEPENDENCIES_CHECK=off ASSIMP_INTERNAL=yes binaries-mbspc binaries-q3map2
# (the dependency check asks for Qt, which only the editor needs; q3map2 then
# links the bundled install/libassimp_.so).
# Each step's time goes to the output. Until O-41 vis took 4 min on the Mac
# and 9.5 min on Titan: q3map2's default 1024 unit blocks cut the open map
# into some 2000 clusters, most of them sky. gen_stadium.py now sets
# "_blocksize" "1024 1024 0" and most brushes are detail; see BACKLOG.md O-41
# for the times.
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=${1:-$here/../../../build/olympics-map}
# absolute: q3map2 runs from inside it and is given $out/fs
mkdir -p "$out" && out=$(cd "$out" && pwd)
if [ -z "$Q3MAP2_THREADS" ]; then
    case "$(uname -s)" in
        Darwin) Q3MAP2_THREADS=1 ;;
        *) Q3MAP2_THREADS=$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || echo 1) ;;
    esac
fi
BSPC_THREADS=${BSPC_THREADS:-1}
case "$OLY_VIS" in
    ""|full) visflags= ;;
    fast) visflags=-fast ;;
    *) echo "OLY_VIS is full or fast, not $OLY_VIS"; exit 1 ;;
esac
if [ -z "$QL_BASEPATH" ]; then
    case "$(uname -s)" in
        Darwin) QL_BASEPATH="$HOME/Library/Application Support/ioquakelive" ;;
        *) QL_BASEPATH="$HOME/.steam/steam/steamapps/common/Quake Live" ;;
    esac
fi
nrc=$HOME/src/other/netradiant-custom/install
if [ -z "$Q3MAP2" ]; then
    Q3MAP2=$(command -v q3map2 || true)
    [ -n "$Q3MAP2" ] || Q3MAP2=$nrc/q3map2
fi
command -v "$Q3MAP2" > /dev/null || { echo "no q3map2 at $Q3MAP2 (set Q3MAP2=/path/to/q3map2)"; exit 1; }
if [ -z "$BSPC" ]; then
    BSPC=$(command -v mbspc || command -v bspc || true)
    [ -z "$BSPC" ] && [ -x "$nrc/mbspc" ] && BSPC=$nrc/mbspc
fi
echo "using q3map2 $Q3MAP2"
echo "using bspc ${BSPC:-none}"
echo "using threads: q3map2 $Q3MAP2_THREADS, bspc $BSPC_THREADS; vis ${OLY_VIS:-full}"
python3 "$here/gen_stadium.py" "$out"
cd "$out"
# our shaders (written by gen_stadium.py) as a second game path for q3map2
mkdir -p fs/baseq3/scripts && cp scripts/oly_stadium.shader fs/baseq3/scripts/
q() { "$Q3MAP2" -threads "$Q3MAP2_THREADS" -fs_basepath "$QL_BASEPATH" -fs_basepath "$out/fs" -game quakelive "$@"; }
t0=$(date +%s)
took() { t1=$(date +%s); echo "$1: $((t1 - t0)) s"; t0=$t1; }
q -meta oly_stadium.map > bsp.log
grep -i "leak" bsp.log && { echo "map leaks, see $out/bsp.log"; exit 1; }
# O-54: kit.fitted() maps the trampoline target's image assuming q3map2
# does not find it (so takes it as 64 x 64, kit.Q3MAP2_IMAGE_PX)
grep -q "Couldn't find image for shader textures/oly/tr_target" bsp.log ||
    { echo "q3map2 found textures/oly/tr_target's image: fix kit.Q3MAP2_IMAGE_PX, see $out/bsp.log"; exit 1; }
took bsp
q -vis $visflags -saveprt oly_stadium.map > vis.log
took vis
q -light -fast -samples 2 -patchshadows oly_stadium.map > light.log
took light
rm -f oly_stadium.aas
if [ -n "$BSPC" ] && [ "$BSPC" != none ]; then
    # without -forcesidesvisible mbspc stops with "no entities inside" on this map
    "$BSPC" -threads "$BSPC_THREADS" -optimize -forcesidesvisible -bsp2aas oly_stadium.bsp > aas.log 2>&1 ||
        { tail -20 aas.log; echo "bspc failed, see $out/aas.log"; exit 1; }
    [ -s oly_stadium.aas ] || { echo "bspc wrote no oly_stadium.aas, see $out/aas.log"; exit 1; }
    rm -f bspc.log
    took bspc
else
    echo "warning: no bspc (set BSPC=/path/to/mbspc): oly_stadium.pk3 has no .aas, so no bots"
fi
rm -rf pk3 && mkdir -p pk3/maps pk3/olympics/maps pk3/scripts pk3/textures/oly
cp oly_stadium.bsp pk3/maps/
[ -f oly_stadium.aas ] && cp oly_stadium.aas pk3/maps/
cp olympics/maps/oly_stadium.json pk3/olympics/maps/
cp scripts/oly_stadium.shader pk3/scripts/
# the flags' body colours (O-20, gen_stadium.py FLAG_BODIES)
cp textures/oly/*.tga pk3/textures/oly/
# the announcer's clips (O-48, misc/olympics/announcer/gen_announcer.py)
mkdir -p pk3/sound/oly
cp -R "$here/../announcer/sound/oly/announcer" pk3/sound/oly/
(cd pk3 && rm -f ../oly_stadium.pk3 && zip -qr ../oly_stadium.pk3 maps olympics scripts textures sound)
echo "built $out/oly_stadium.pk3"
