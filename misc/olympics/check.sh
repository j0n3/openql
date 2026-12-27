#!/bin/sh
# Olympics verdict: game modules build, records regression test, stadium map
# builds without leaks, and a smoke test loads the map in a dedicated engine
# (no window), steps through every event and runs whole rounds, then again
# with the map's station file taken out. Run from anywhere:
#   misc/olympics/check.sh              (Q3MAP2 and QL_BASEPATH as in build_stadium.sh)
#   SKIP_MAP=1 misc/olympics/check.sh   (no map build; the smoke uses the last pk3)
#   SKIP_SMOKE=1 misc/olympics/check.sh (no engine build, no smoke test)
# The smoke test runs a third time with a planted error, to prove it can fail.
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

echo "== hud regression"
cc tests/olympics_hud_regression.c "$b"/qcommon/q_shared.o "$b"/qcommon/q_math.o -Icode/qcommon -lm \
    -o build/olympics-hud-test
build/olympics-hud-test > "$log/hud.log" 2>&1 ||
    { tail -20 "$log/hud.log"; echo "FAIL: hud regression"; exit 1; }

echo "== client guid regression"
cc tests/client_guid_regression.c code/qcommon/md5.c code/qcommon/q_shared.c code/qcommon/q_math.c -lm \
    -o build/client-guid-test > "$log/guid-build.log" 2>&1 ||
    { tail -20 "$log/guid-build.log"; echo "FAIL: client guid regression build"; exit 1; }
build/client-guid-test > "$log/guid.log" 2>&1 ||
    { tail -20 "$log/guid.log"; echo "FAIL: client guid regression"; exit 1; }

if [ -z "$SKIP_MAP" ]; then
    echo "== stadium map"
    misc/olympics/stadium/build_stadium.sh "$root/build/olympics-map" > "$log/map.log" 2>&1 ||
        { tail -20 "$log/map.log"; echo "FAIL: stadium map"; exit 1; }
fi
if [ -z "$SKIP_SMOKE" ]; then
    echo "== engine"
    make release BUILD_CLIENT=1 BUILD_GAME_QVM=0 BUILD_RENDERER_OPENGL1=0 BUILD_RENDERER_OPENGL2=0 \
        BUILD_RENDERER_VULKAN=0 -j4 > "$log/make-engine.log" 2>&1 ||
        { tail -30 "$log/make-engine.log"; echo "FAIL: engine build, see $log/make-engine.log"; exit 1; }
    echo "== smoke"
    SMOKE_LOG="$log/smoke.log" misc/olympics/smoke.sh "$root/build/olympics-map/oly_stadium.pk3" > "$log/smoke.out" 2>&1 ||
        { cat "$log/smoke.out"; echo "FAIL: smoke test, see $log/smoke.log"; exit 1; }
    tail -1 "$log/smoke.out"
    echo "== smoke without stations"
    # the same map with its station file taken out: the mode must say so
    nost=$root/build/olympics-map/nostations
    mkdir -p "$nost"
    rm -f "$nost/oly_stadium.pk3"
    cp "$root/build/olympics-map/oly_stadium.pk3" "$nost/oly_stadium.pk3"
    zip -q -d "$nost/oly_stadium.pk3" olympics/maps/oly_stadium.json
    SMOKE_STATIONS=0 SMOKE_LOG="$log/smoke-nostations.log" misc/olympics/smoke.sh "$nost/oly_stadium.pk3" \
        > "$log/smoke-nostations.out" 2>&1 ||
        { cat "$log/smoke-nostations.out"; echo "FAIL: smoke test without stations, see $log/smoke-nostations.log"; exit 1; }
    tail -1 "$log/smoke-nostations.out"
    echo "== smoke can fail"
    # a planted unknown event: the smoke test must catch it in the console
    SMOKE_EXPECT_FAIL="usage: oly_event" SMOKE_LOG="$log/smoke-expect-fail.log" \
        misc/olympics/smoke.sh "$root/build/olympics-map/oly_stadium.pk3" > "$log/smoke-expect-fail.out" 2>&1 ||
        { cat "$log/smoke-expect-fail.out"; echo "FAIL: the smoke test did not fail as expected, see $log/smoke-expect-fail.log"; exit 1; }
    tail -1 "$log/smoke-expect-fail.out"
fi
echo "OLYMPICS CHECK OK"
