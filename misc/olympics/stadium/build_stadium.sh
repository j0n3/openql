#!/bin/sh
# Builds oly_stadium.pk3: generates the .map, compiles it with q3map2 and
# packs the BSP with its Olympics station file.
#   Q3MAP2=/path/to/q3map2 QL_BASEPATH=/path/with/baseq3 ./build_stadium.sh [outdir]
# q3map2 runs single threaded: its threads crash on macOS (small stacks).
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=${1:-$here/../../../build/olympics-map}
Q3MAP2=${Q3MAP2:-q3map2}
QL_BASEPATH=${QL_BASEPATH:-"$HOME/Library/Application Support/ioquakelive"}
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
rm -rf pk3 && mkdir -p pk3/maps pk3/olympics/maps pk3/scripts
cp oly_stadium.bsp pk3/maps/
cp olympics/maps/oly_stadium.json pk3/olympics/maps/
cp scripts/oly_stadium.shader pk3/scripts/
(cd pk3 && rm -f ../oly_stadium.pk3 && zip -qr ../oly_stadium.pk3 maps olympics scripts)
echo "built $out/oly_stadium.pk3"
