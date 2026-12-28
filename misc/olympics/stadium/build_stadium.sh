#!/bin/sh
# Builds oly_stadium.pk3: generates the .map, compiles it with q3map2 and
# packs the BSP with its Olympics station file.
#   Q3MAP2=/path/to/q3map2 QL_BASEPATH=/path/with/baseq3 ./build_stadium.sh [outdir]
# Without Q3MAP2 it takes q3map2 from the PATH, else the one in
# netradiant-custom ($HOME/src/other/netradiant-custom/install/q3map2).
# q3map2 runs single threaded: its threads crash on macOS (small stacks).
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
# The stadium takes about 25 s and 300 MB single threaded on the Mac; on Titan
# the whole build takes 3.5 min (light 74 s, vis 61 s, mbspc 70 s). The .aas
# is 2.3 MB.
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=${1:-$here/../../../build/olympics-map}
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
mkdir -p "$out"
python3 "$here/gen_stadium.py" "$out"
cd "$out"
# our shaders (written by gen_stadium.py) as a second game path for q3map2
mkdir -p fs/baseq3/scripts && cp scripts/oly_stadium.shader fs/baseq3/scripts/
q() { "$Q3MAP2" -threads 1 -fs_basepath "$QL_BASEPATH" -fs_basepath "$out/fs" -game quakelive "$@"; }
q -meta oly_stadium.map > bsp.log
grep -i "leak" bsp.log && { echo "map leaks, see $out/bsp.log"; exit 1; }
q -vis -saveprt oly_stadium.map > vis.log
q -light -fast -samples 2 -patchshadows oly_stadium.map > light.log
rm -f oly_stadium.aas
if [ -n "$BSPC" ] && [ "$BSPC" != none ]; then
    # without -forcesidesvisible mbspc stops with "no entities inside" on this map
    "$BSPC" -threads 1 -optimize -forcesidesvisible -bsp2aas oly_stadium.bsp > aas.log 2>&1 ||
        { tail -20 aas.log; echo "bspc failed, see $out/aas.log"; exit 1; }
    [ -s oly_stadium.aas ] || { echo "bspc wrote no oly_stadium.aas, see $out/aas.log"; exit 1; }
    rm -f bspc.log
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
(cd pk3 && rm -f ../oly_stadium.pk3 && zip -qr ../oly_stadium.pk3 maps olympics scripts textures)
echo "built $out/oly_stadium.pk3"
