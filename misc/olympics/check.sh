#!/bin/sh
# Olympics verdict: game modules build, records regression test, stadium map
# builds without leaks. Run from anywhere:
#   misc/olympics/check.sh            (Q3MAP2 and QL_BASEPATH as in build_stadium.sh)
#   SKIP_MAP=1 misc/olympics/check.sh (code only)
# Prints "OLYMPICS CHECK OK" at the end, or stops at the first failure.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
case "$(uname -s)" in
    Darwin) plat=darwin-$(uname -m) ;;
    *) plat=linux-$(uname -m) ;;
esac
log=${CHECK_LOG_DIR:-$root/build}/olympics-check
mkdir -p "$log"

echo "== game modules"
make release BUILD_CLIENT=0 BUILD_SERVER=0 BUILD_GAME_QVM=0 -j4 > "$log/make.log" 2>&1 ||
    { tail -30 "$log/make.log"; echo "FAIL: game build, see $log/make.log"; exit 1; }
grep -E "g_(gametype_)?olympics[a-z_]*\.c.*warning" "$log/make.log" &&
    { echo "FAIL: warnings in olympics code"; exit 1; }

echo "== records regression"
b=build/release-$plat/baseq3
for flags in "" "-DNDEBUG"; do
    cc -DQAGAME $flags tests/olympics_records_regression.c "$b"/game/g_olympics_records.o \
        "$b"/game/g_olympics_json.o "$b"/game/g_olympics_stations.o "$b"/game/g_json.o \
        "$b"/qcommon/q_math.o "$b"/qcommon/q_shared.o -lm -o build/olympics-records-test
    build/olympics-records-test > "$log/records$flags.log" 2>&1 ||
        { tail -20 "$log/records$flags.log"; echo "FAIL: records regression $flags"; exit 1; }
done

if [ -z "$SKIP_MAP" ]; then
    echo "== stadium map"
    misc/olympics/stadium/build_stadium.sh "$root/build/olympics-map" > "$log/map.log" 2>&1 ||
        { tail -20 "$log/map.log"; echo "FAIL: stadium map"; exit 1; }
fi
echo "OLYMPICS CHECK OK"
