#!/bin/sh
# Olympics smoke test: loads oly_stadium in a dedicated engine (no window, no
# renderer, no sound, no network) and steps through every event.
#   misc/olympics/smoke.sh [map.pk3]
# Needs the engine and game modules built (make release BUILD_CLIENT=1) and the
# map pk3 (build_stadium.sh). Reads the stock Quake Live pak from QL_BASEPATH
# (read only); everything the engine writes goes to a temporary homepath.
#   QL_BASEPATH    dir with baseq3/pak00.pk3 (default as in build_stadium.sh)
#   SMOKE_EVENTS   events to step through (default: the whole playlist)
#   SMOKE_STATIONS station count the map must load (default 7)
#   SMOKE_LOG      console log (default build/olympics-check/smoke.log)
#   SMOKE_BOT      1: also add a bot and check it moves (needs the .aas in the pk3)
# Prints "SMOKE OK" or "SMOKE FAIL: <reason>" and exits non zero on failure.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
case "$(uname -s)" in
    Darwin) plat=darwin-$(uname -m) ;;
    *) plat=linux-$(uname -m) ;;
esac
bin=$root/build/release-$plat/openql.$(uname -m)
pk3=${1:-$root/build/olympics-map/oly_stadium.pk3}
QL_BASEPATH=${QL_BASEPATH:-"$HOME/Library/Application Support/ioquakelive"}
events=${SMOKE_EVENTS:-"longjump strafe rjhigh strafejump timetrial sprint platforms icefall hurdles padjump"}
stations=${SMOKE_STATIONS:-7}
log=${SMOKE_LOG:-$root/build/olympics-check/smoke.log}
wait_s=20

fail() { echo "SMOKE FAIL: $*"; [ -f "$log" ] && { echo "--- last lines of $log"; tail -15 "$log"; }; exit 1; }

[ -x "$bin" ] || fail "no engine at $bin (make release BUILD_CLIENT=1)"
[ -f "$pk3" ] || fail "no map pk3 at $pk3 (build_stadium.sh)"
[ -f "$QL_BASEPATH/baseq3/pak00.pk3" ] || fail "no Quake Live pak at $QL_BASEPATH/baseq3/pak00.pk3 (set QL_BASEPATH)"
command -v timeout > /dev/null || fail "needs timeout (coreutils)"

tmpdir=${TMPDIR:-/tmp}
tmp=$(mktemp -d "${tmpdir%/}/olympics-smoke.XXXXXX")
# the engine's command line takes "//" as a comment: the homepath would be cut
# short and land somewhere else
case "$tmp$QL_BASEPATH" in *//*) rm -rf "$tmp"; fail "a path has \"//\": $tmp, $QL_BASEPATH" ;; esac
pid=
cleanup() {
    exec 3>&-
    # only the engine this script started, by its pid (timeout passes it on)
    if [ -n "$pid" ]; then
        kill "$pid" 2> /dev/null || true
        wait "$pid" 2> /dev/null || true
    fi
    rm -rf "$tmp"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM PIPE

mkdir -p "$tmp/home/baseq3" "$(dirname "$log")"
ln -s "$pk3" "$tmp/home/baseq3/oly_stadium.pk3"
mkfifo "$tmp/in"
: > "$log"

# dedicated 1: no client, so no window, renderer, sound or input.
# com_build 1: no Steam game server and no workshop. net_enabled 0: no sockets.
# The game modules come from the build's iobin.pk3 (fs_apppath is the binary's
# dir); the engine extracts them into the temporary homepath.
timeout 180 "$bin" +set dedicated 1 +set com_build 1 +set net_enabled 0 \
    +set fs_steampath "" +set fs_homepath "$tmp/home" +set fs_basepath "$QL_BASEPATH" \
    +set sv_idleExit 0 +set oly_enable 1 ${SMOKE_BOT:++set bot_enable 1} < "$tmp/in" > "$log" 2>&1 &
pid=$!
exec 3> "$tmp/in"

send() { echo "$*" >&3; }
alive() { kill -0 "$pid" 2> /dev/null; }
# errors that end the test at once, whatever we wait for
check_errors() {
    # a renderer means a window may be open: stop the engine at once
    if grep -q -E "SDL using driver|GL_RENDERER|Initializing OpenGL|Initializing Renderer" "$log"; then
        fail "the engine started a renderer: a window may have opened"
    fi
    if grep -n -E "^\*\*\*\*\*\*|^ERROR:|Sys_Error|Segmentation|usage: oly_event|olympics: (could not parse|unknown event)|has a bad size|olympics is not enabled" "$log" > "$tmp/err"; then
        fail "error in the console: $(head -1 "$tmp/err")"
    fi
}
# wait_for <grep -E pattern> <min count> <what>
wait_for() {
    n=0
    while [ $n -lt $((wait_s * 10)) ]; do
        [ "$(grep -c -E -e "$1" "$log")" -ge "$2" ] 2> /dev/null && { check_errors; return 0; }
        check_errors
        alive || fail "engine died waiting for $3"
        sleep 0.1
        n=$((n + 1))
    done
    alive || fail "engine died waiting for $3"
    fail "no $3 after ${wait_s}s (hang or missing line)"
}

started=$(date +%s)
wait_for "--- Common Initialization Complete ---" 1 "engine start"
[ "$(grep -A1 "^Current search path:" "$log" | sed -n 2p)" = "$tmp/home/baseq3" ] ||
    fail "the engine is not using the temporary homepath $tmp/home"
send "devmap oly_stadium race"
wait_for "^olympics: enabled" 1 "'olympics: enabled'"
grep -q "^olympics: $stations stations from olympics/maps/oly_stadium.json" "$log" ||
    fail "map did not load $stations stations: $(grep "^olympics: .*station" "$log" | head -1 | grep . || echo "no \"olympics: N stations\" line")"

for e in $events; do
    before=$(grep -c "^Olympics: intro $e (" "$log" || true)
    send "oly_event $e"
    wait_for "^Olympics: intro $e \\(" $((before + 1)) "intro of $e"
    send "oly_status"
    wait_for "^olympics: intro, event $e, " $((before + 1)) "status of $e"
    echo "  $e: intro ok"
done

if [ -n "$SMOKE_BOT" ]; then
    # Bots stand still in race (no items, no enemies), so this reloads the map
    # in FFA with two bots, which go for each other. bot_testclusters prints
    # each player's AAS area every frame: bots that walk show several areas.
    aas="(loaded|can't open) maps/oly_stadium\.aas"
    before=$(grep -c -E "$aas" "$log" || true)
    send "devmap oly_stadium ffa"
    wait_for "$aas" $((before + 1)) "AAS load in ffa"
    grep -E "$aas" "$log" | tail -1 | grep -q "^loaded" ||
        fail "no maps/oly_stadium.aas in the pk3 (build_stadium.sh with BSPC)"
    wait_for "^AAS initialized" $((before + 1)) "AAS initialization"
    send "set bot_testclusters 1"
    send "addbot sarge 1"
    send "addbot grunt 1"
    sleep 12
    send "set bot_testclusters 0"
    check_errors
    grep -n -i -E "aas file .* (version|out of date)" "$log" > "$tmp/err" &&
        fail "AAS error: $(head -1 "$tmp/err")"
    [ "$(grep -c "^ClientBegin:" "$log")" -ge 2 ] || fail "the bots did not enter the game"
    areas=$(tr '\r' '\n' < "$log" | sed -n 's/^area \([0-9]*\), cluster.*/\1/p' | sort -u | wc -l | tr -d ' ')
    [ "$areas" -ge 4 ] || fail "the bots did not move (AAS areas seen: $areas)"
    echo "  bots: walked through $areas AAS areas"
fi

send "quit"
n=0
while alive && [ $n -lt 100 ]; do sleep 0.1; n=$((n + 1)); done
alive && fail "engine did not quit within 10s"
rc=0
wait "$pid" || rc=$?
pid=
check_errors
[ $rc -eq 0 ] || fail "engine exit code $rc"
echo "SMOKE OK ($(($(date +%s) - started))s, $(echo $events | wc -w | tr -d ' ') events)"
