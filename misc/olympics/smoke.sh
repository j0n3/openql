#!/bin/sh
# Olympics smoke test: loads oly_stadium in a dedicated engine (no window, no
# renderer, no sound, no network), steps through every event's intro, then runs
# whole rounds (intro, practice, competition, podium) with nobody playing.
#   misc/olympics/smoke.sh [map.pk3]
# Needs the engine and game modules built (make release BUILD_CLIENT=1) and the
# map pk3 (build_stadium.sh). Reads the stock Quake Live pak from QL_BASEPATH
# (read only); everything the engine writes goes to a temporary homepath.
#   QL_BASEPATH    dir with baseq3/pak00.pk3 (default as in build_stadium.sh:
#                  the ioquakelive folder on macOS, the Steam Quake Live
#                  folder on Linux). The engine gets a staged copy of it as
#                  fs_basepath: links to everything in its baseq3 plus the
#                  build's iobin.pk3, which the engine only takes from
#                  fs_basepath (or the binary's folder, on macOS only).
#   SMOKE_EVENTS   events to step through (default: the whole playlist, or
#                  the events that need no station when SMOKE_STATIONS is 0)
#   SMOKE_STATIONS station count the map must load (default: as many as the
#                  pk3's olympics/maps/oly_stadium.json lists). With 0 the pk3
#                  must have no olympics/maps/oly_stadium.json, and the mode
#                  must say so.
#   SMOKE_ROUNDS   whole rounds, as event:driver; driver "clock" runs on 1 s
#                  phases, "next" ends each phase with oly_next (default:
#                  longjump:clock sprint:next icefall:next, or longjump:clock
#                  with no stations)
#   SMOKE_LOG      console log (default build/olympics-check/smoke.log)
#   SMOKE_EXPECT_FAIL  proves the test can fail: once the map is up it asks
#                  for an event that does not exist (not with SMOKE_STEAM: there
#                  a planted config is the error), and the run passes only
#                  if it fails with a reason that has this text in it
#   SMOKE_BOT      1: at the end, two bots join a long jump round, jump, and
#                  run a sprint, the hurdles and the jump pad long jump (O-13,
#                  O-22), then every other event (O-51: each has a pilot); with SMOKE_STATIONS 0 they only long jump, with no
#                  station (O-22), and the step ends there; else reload the map in FFA with two
#                  bots and check they walk (needs maps/oly_stadium.aas in the pk3); 0 or
#                  empty: off
#   SMOKE_BOT_PILOT  sets oly_botPilot for the bot step (0: the bots do not
#                  run the events, so the step fails: the red run of O-13)
#   SMOKE_STEAM    1: keep the Steam path, so the real Quake Live configs in it
#                  and in QL_BASEPATH apply (server.cfg, autoexec.cfg, ...), and
#                  plant no server.cfg. Prints "  steam: ..." lines with what
#                  the configs did, and fails if the engine wrote into either.
#   SMOKE_STEAMPATH  with SMOKE_STEAM, use this Steam path instead of the one
#                  the engine finds (to test a planted config)
#   SMOKE_PHYSICS  oly_physics for the run, vq3 or cpm (O-26; default: none
#                  set, so the game's default, cpm). Checks the log line, that
#                  a planted mark from before O-26 (keyed by the race factory's
#                  rules hash, PQL) is filed under cpm only on a cpm server,
#                  and that every round's key has the physics in it
# Prints "SMOKE OK" or "SMOKE FAIL: <reason>" and exits non zero on failure.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
case "$(uname -s)" in
    Darwin) plat=darwin-$(uname -m) ;;
    *) plat=linux-$(uname -m) ;;
esac
bin=$root/build/release-$plat/openql.$(uname -m)
pk3=${1:-$root/build/olympics-map/oly_stadium.pk3}
if [ -z "$QL_BASEPATH" ]; then
    case "$(uname -s)" in
        Darwin) QL_BASEPATH="$HOME/Library/Application Support/ioquakelive" ;;
        *) QL_BASEPATH="$HOME/.steam/steam/steamapps/common/Quake Live" ;;
    esac
fi
iobin=$root/build/release-$plat/baseq3/iobin.pk3
# the stations the map must load: as many as its station file lists
stations=${SMOKE_STATIONS:-$(unzip -p "$pk3" olympics/maps/oly_stadium.json 2> /dev/null |
    python3 -c 'import json, sys; print(len(json.load(sys.stdin)["stations"]))' 2> /dev/null || echo 7)}
# O-31: the weapon movement events (their rules are in the records
# regression, TestWeaponEvents)
weapon_events="rjlong rjdouble pcheight pctime pcledges gjlong gjplatform rpcombo rjtunnel"
# O-36: the ones with a bot pilot (the bot step wants a mark from each bot);
# O-43 added pcledges, O-51 the rest. Under VQ3 pctime is not played (CPM
# only) and rpcombo's wall is out of a bot's reach (BACKLOG O-51).
bot_weapon=$weapon_events
[ "${SMOKE_PHYSICS:-cpm}" = vq3 ] && bot_weapon="rjlong rjdouble pcheight pcledges gjlong gjplatform rjtunnel"
# O-45: the tunnel races, one lap of the tunnel under the slide lap with a
# weapon each; each has a bot pilot (the course step below)
tunnel_events="tunnelplasma tunnelrocket tunnelbfg"
# O-58: the BFG tube in the park's second row, with the tunnel races' rules and pilot
tunnel_events="$tunnel_events bfgtube"
# O-39: the events with the solo view (each player sees only themselves)
solo_events="flickrail runrail skeet lgtrack rocketmove raildist flyingtarget $weapon_events $tunnel_events"
# O-56: rocket stacking, at a wall and at a ramp: solo view, a bot pilot each (the bot step, with the weapon events)
stack_events="stackwall stackramp"
solo_events="$solo_events $stack_events"
bot_weapon="$bot_weapon $stack_events"
is_solo() { case " $solo_events " in *" $1 "*) return 0 ;; esac; return 1; }
if [ "$stations" = 0 ]; then
    events=${SMOKE_EVENTS:-"longjump strafe rjhigh"}
    rounds=${SMOKE_ROUNDS:-"longjump:clock"}
else
    events=${SMOKE_EVENTS:-"longjump strafe rjhigh strafejump timetrial sprint platforms icefall hurdles padjump
        flickrail runrail skeet lgtrack rocketmove raildist flyingtarget $weapon_events
        run bhopcurve slalom obstacles iceline icecircuit slidelap bobsleigh $tunnel_events pentathlon relay teamtrial"}
    rounds=${SMOKE_ROUNDS:-"longjump:clock sprint:next icefall:next rjlong:next flickrail:clock"}
fi
# O-30: the movement jumps, in the park's jump venue
[ -z "$SMOKE_EVENTS" ] && [ "$stations" != 0 ] && events="$events circlejump rampjump trampoline drop"
# O-55: the skate halfpipe, in the park's second row
[ -z "$SMOKE_EVENTS" ] && [ "$stations" != 0 ] && events="$events halfpipe"
[ -z "$SMOKE_EVENTS" ] && [ "$stations" != 0 ] && events="$events $stack_events"
log=${SMOKE_LOG:-$root/build/olympics-check/smoke.log}
[ "$SMOKE_BOT" = 0 ] && SMOKE_BOT=
steam=${SMOKE_STEAM:-}
[ "$steam" = 0 ] && steam=
wait_s=20
physics=${SMOKE_PHYSICS:-cpm}
case "$physics" in vq3|cpm) ;; *) echo "SMOKE FAIL: SMOKE_PHYSICS must be vq3 or cpm"; exit 1 ;; esac

expect_fail=${SMOKE_EXPECT_FAIL:-}
fail() {
    if [ -n "$expect_fail" ]; then
        case "$*" in
            *"$expect_fail"*) echo "SMOKE OK (failed as expected: $*)"; exit 0 ;;
        esac
        expect_fail=
        set -- "expected a failure with \"$SMOKE_EXPECT_FAIL\", got: $*"
    fi
    echo "SMOKE FAIL: $*"; [ -f "$log" ] && { echo "--- last lines of $log"; tail -15 "$log"; }; exit 1; }

[ -x "$bin" ] || fail "no engine at $bin (make release BUILD_CLIENT=1)"
[ -f "$pk3" ] || fail "no map pk3 at $pk3 (build_stadium.sh)"
[ -f "$QL_BASEPATH/baseq3/pak00.pk3" ] || fail "no Quake Live pak at $QL_BASEPATH/baseq3/pak00.pk3 (set QL_BASEPATH)"
[ -f "$iobin" ] || fail "no game modules at $iobin (make release)"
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

mkdir -p "$tmp/home/baseq3" "$tmp/base/baseq3" "$(dirname "$log")"
ln -s "$pk3" "$tmp/home/baseq3/oly_stadium.pk3"
# The staged basepath: the real install's baseq3 (pak00.pk3, and its configs
# for SMOKE_STEAM) as links, plus the build's iobin.pk3. Off macOS the engine
# has no fs_apppath, so this is the only way it finds the game modules.
for f in "$QL_BASEPATH"/baseq3/* "$QL_BASEPATH"/baseq3/.[!.]*; do
    [ -e "$f" ] || continue
    case "${f##*/}" in iobin.pk3) continue ;; esac
    ln -s "$f" "$tmp/base/baseq3/${f##*/}"
done
ln -s "$iobin" "$tmp/base/baseq3/iobin.pk3"
mkfifo "$tmp/in"
if [ -n "$steam" ]; then
    # the real configs: the Steam path is the engine's own unless given
    if [ -n "$SMOKE_STEAMPATH" ]; then
        set -- +set fs_steampath "$SMOKE_STEAMPATH"
    else
        set --
    fi
    # anything newer than this in the real installs was written by the engine
    : > "$tmp/marker"
    sleep 1
else
    # A Quake Live server.cfg sets serverstartup (O-15): a dedicated server
    # runs it after the command line, and it must not load another map over
    # the one the command line asked for
    echo 'set serverstartup "map campgrounds ffa"' > "$tmp/home/baseq3/server.cfg"
    set -- +set fs_steampath ""
fi
: > "$log"

# dedicated 1: no client, so no window, renderer, sound or input.
# com_build 1: no Steam game server and no workshop. net_enabled 0: no sockets.
# The game modules come from the build's iobin.pk3 (linked into the staged
# basepath); the engine extracts them into the temporary homepath. The map comes
# from the command line, as on a real server, so serverstartup must not run.
# The engine's whole life is capped: 1500 s (O-33's team rounds and the five
# pentathlon legs with the bots added about 2 minutes to the bot step, O-45's
# tunnel laps 2.5 to 3.5 more, O-51's pilots in every event about 5 more).
timeout 1500 "$bin" +set dedicated 1 +set com_build 1 +set net_enabled 0 \
    "$@" +set fs_homepath "$tmp/home" +set fs_basepath "$tmp/base" \
    +set sv_idleExit 0 +set oly_enable 1 ${SMOKE_BOT:++set bot_enable 1} \
    ${SMOKE_PHYSICS:++set oly_physics $SMOKE_PHYSICS} \
    +devmap oly_stadium race < "$tmp/in" > "$log" 2>&1 &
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
    if grep -n -E "^\*\*\*\*\*\*|^ERROR:|Sys_Error|Segmentation|Flooding the server|usage: oly_event|olympics: (could not parse|unknown event|bad event|event [a-z0-9_]+ has no station on this map)|has a bad size|olympics is not enabled" "$log" > "$tmp/err"; then
        fail "error in the console: $(head -1 "$tmp/err")"
    fi
    # noise a dedicated Olympics server must not print (O-10, O-11, O-14):
    # files it does not need, and the messages that have their own log line
    # echoed as broadcasts next to it: the intro's rules, the round's results,
    # the time left, who is out, a new record, each mark or foul, and a heat
    # run again
    if grep -n -E "rotation file not found: mappool\.txt|file not found: access\.txt|^broadcast: print .*(next event is|ended with no valid marks|Olympics: results for|seconds left in|is out, [0-9]+ left|New server record|heat is run again|\^7  \^(3[0-9]|1foul))" "$log" > "$tmp/err"; then
        fail "noise in the console: $(head -1 "$tmp/err")"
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

count_lines() { grep -c -E -e "$1" "$log" || true; }
started=$(date +%s)
wait_for "--- Common Initialization Complete ---" 1 "engine start"
[ "$(grep -A1 "^Current search path:" "$log" | sed -n 2p)" = "$tmp/home/baseq3" ] ||
    fail "the engine is not using the temporary homepath $tmp/home"
wait_for "^olympics: enabled" 1 "'olympics: enabled'"
if [ -n "$steam" ]; then
    # what the real configs did: the Steam path, the configs run, and the
    # cvars they tend to change
    send "fs_steampath"
    sleep 0.5
    sp=$(sed -n 's/^"fs_steampath" is:"\([^"^]*\).*/\1/p' "$log" | tail -1)
    echo "  steam: path ${sp:-(none found)}"
    echo "  steam: configs run: $(sed -n 's/^execing //p' "$log" | tr '\n' ' ')"
    echo "  steam: configs missing: $(sed -n "s/^couldn't exec //p" "$log" | tr '\n' ' ')"
    for c in g_gametype sv_hostname serverstartup sv_mapPoolFile sv_maxclients bot_enable fs_game; do
        send "$c"
    done
    sleep 1
    for c in g_gametype sv_hostname serverstartup sv_mapPoolFile sv_maxclients bot_enable fs_game; do
        if grep -q "^\"$c\" is:" "$log"; then
            v=\"$(sed -n "s/^\"$c\" is:\"\([^\"]*\)\".*/\1/p" "$log" | tail -1 | sed 's/\^7$//')\"
        else
            v="(unset)"
        fi
        echo "  steam: $c = $v"
        [ "$c" = sv_maxclients ] && maxclients=$(echo "$v" | tr -d '"')
    done
    grep -E "^olympics: enabled|^serverstartup skipped|^Unknown command|rotation file" "$log" | sed 's/^/  steam: /'
    # medals need two players (oly_minMedalPlayers), so does the bot step
    [ "${maxclients:-0}" -ge 2 ] 2> /dev/null ||
        fail "the real config sets sv_maxclients \"$maxclients\": Olympics needs at least 2 players"
else
    grep -q "^execing server.cfg" "$log" || fail "the engine did not run the planted server.cfg"
fi
if [ "$stations" = 0 ]; then
    want="^olympics: no station file olympics/maps/oly_stadium.json, 0 stations"
else
    want="^olympics: $stations stations from olympics/maps/oly_stadium.json"
fi
grep -q "$want" "$log" ||
    fail "map did not load $stations stations: $(grep "^olympics: .*station" "$log" | head -1 | grep . || echo "no \"olympics: ... station\" line")"
# O-26: the physics preset, at map start, and the records it keys
line=$(grep -E "^olympics: physics " "$log" | tail -1)
echo "$line" | grep -q -E "^olympics: physics $physics, [0-9]+ cvars set, record keys $physics-[0-9a-f]{8}\$" ||
    fail "no \"olympics: physics $physics, ...\" line: ${line:-none}"
rules=${line##* }
legacy=$(sed -n -E 's/^olympics: marks from before O-26 \(rules ([0-9a-f]{8}).*/\1/p' "$log" | tail -1)
[ -n "$legacy" ] || fail "no \"olympics: marks from before O-26\" line"
# a mark saved before O-26 on the race factory (PQL): filed under cpm on a
# cpm server, left alone on a vq3 one. The game reads the files at map start.
old_id=76561198000000099
old_file=$tmp/home/baseq3/olympics/players/$old_id.json
mkdir -p "$(dirname "$old_file")"
printf '{"steamId": "%s", "lastName": "Old", "pb": {"longjump@*#r1-%s": {"score": 7000, "date": "2026-01-01 10:00:00", "attempts": 3}}, "medals": {"gold": 1, "silver": 0, "bronze": 0}}' \
    "$old_id" "$legacy" > "$old_file"
# O-35: marks saved from O-26 to O-35, keyed without the plasma gun and the
# grenade: filed under the new rules, but a plasma event's only when the
# factory's plasma and grenade are the preset's (the race factory's are CPM's)
o26=$(sed -n -E 's/^olympics: marks from before O-35 \(rules ([a-z0-9]+-[0-9a-f]{8})\).*/\1/p' "$log" | tail -1)
[ -n "$o26" ] || fail "no \"olympics: marks from before O-35\" line"
mid_file=$tmp/home/baseq3/olympics/players/76561198000000098.json
printf '{"steamId": "76561198000000098", "lastName": "Mid", "pb": {"longjump@*#r1-%s": {"score": 6000, "date": "2026-12-28 10:00:00", "attempts": 1}, "pctime@oly_stadium~0e0e0e0e#r1-%s": {"score": 40000, "date": "2026-12-28 10:01:00", "attempts": 1}}, "medals": {"gold": 0, "silver": 0, "bronze": 0}}' \
    "$o26" "$o26" > "$mid_file"
inits=$(count_lines "^olympics: physics ")
send "map_restart 0"
wait_for "^olympics: physics " $((inits + 1)) "the physics line after map_restart"
again=$(grep -E "^olympics: physics " "$log" | tail -1)
[ "$again" = "$line" ] || fail "the physics changed over a map_restart: \"$line\", then \"$again\""
if [ "$physics" = cpm ]; then
    wait_for "^olympics: 1 marks from before O-26 in 1 verified player files now keyed $rules\$" 1 "the old mark filed under cpm"
    grep -q "\"longjump@\*#r1-$rules\"" "$old_file" && ! grep -q -- "-$legacy\"" "$old_file" ||
        fail "the old mark is not filed under $rules: $(cat "$old_file")"
else
    grep -q "^olympics: marks from before O-26 (rules $legacy) were made with cpm, not vq3: left as they are" "$log" ||
        fail "no line saying the old marks are left alone on vq3"
    grep -q "\"longjump@\*#r1-$legacy\"" "$old_file" || fail "a vq3 server touched the old mark: $(cat "$old_file")"
fi
if [ "$physics" = cpm ]; then
    wait_for "^olympics: 2 marks from before O-35 in 1 verified player files now keyed $rules\$" 1 "the O-35 marks filed"
    grep -q "\"pctime@oly_stadium~0e0e0e0e#r1-$rules\"" "$mid_file" || fail "the plasma mark is not filed under $rules: $(cat "$mid_file")"
else
    wait_for "^olympics: 1 marks from before O-35 in 1 verified player files now keyed $rules\$" 1 "the O-35 long jump filed"
    grep -q "\"pctime@oly_stadium~0e0e0e0e#r1-$o26\"" "$mid_file" || fail "a vq3 server moved the plasma mark: $(cat "$mid_file")"
fi
grep -q "\"longjump@\*#r1-$rules\"" "$mid_file" || fail "the O-35 long jump is not filed under $rules: $(cat "$mid_file")"
echo "  physics: O-35 marks ($o26) filed under $rules$([ "$physics" = vq3 ] && echo ", the plasma one left")"
echo "  physics: $physics, keys $rules, the mark from before O-26 ($legacy) $([ "$physics" = cpm ] && echo "filed under it" || echo "left alone")"

# with SMOKE_STEAM the error to catch is a planted config, not this event
[ -n "$expect_fail" ] && [ -z "$steam" ] && send "oly_event smoke_expect_fail"

for e in $events; do
    before=$(grep -c "^Olympics: intro $e (" "$log" || true)
    send "oly_event $e"
    wait_for "^Olympics: intro $e \\(" $((before + 1)) "intro of $e"
    send "oly_status"
    # O-33: a combined event's intro is its first leg's
    st=$e
    [ "$e" = pentathlon ] && st="longjump \\(pentathlon 1/5\\)"
    wait_for "^olympics: intro, event $st, " $((before + 1)) "status of $e"
    echo "  $e: intro ok"
done

# count <grep -E pattern>: matching lines in the log so far
count() { grep -c -E -e "$1" "$log" || true; }
# gamestate <when>: Olympics never leaves the warmup (O-12), so g_gameState
# must stay PRE_GAME: no countdown, no match, no timelimit (O-18)
gamestate() {
    b=$(count '^"g_gameState" is:')
    send "g_gameState"
    wait_for '^"g_gameState" is:' $((b + 1)) "g_gameState ($1)"
    gs=$(sed -n 's/^"g_gameState" is:"\([^"^]*\).*/\1/p' "$log" | tail -1)
    [ "$gs" = PRE_GAME ] || fail "g_gameState is \"$gs\" $1, not PRE_GAME"
}
# to_idle <event>: oly_next through the phases of a round with nobody in it
# (an elimination ends by itself) until oly_status says idle
to_idle() {
    b=$(count "^olympics: idle, ")
    n=0
    while [ "$(count "^olympics: idle, ")" -le "$b" ]; do
        [ $n -lt 20 ] || fail "round of $1 did not reach idle with oly_next"
        send "oly_status"
        sleep 0.3
        [ "$(count "^olympics: idle, ")" -gt "$b" ] && break
        send "oly_next"
        sleep 0.3
        check_errors
        alive || fail "engine died stepping $1 to idle"
        n=$((n + 1))
    done
}
gamestate "at the start"
# A whole round with nobody playing. Every phase has its own log line; the
# podium leaves the round idle, as nobody is there for the next intro.
for r in $rounds; do
    e=${r%%:*}
    driver=${r#*:}
    case "$driver" in
        clock) t=1 ;;  # each phase ends on its own after 1 s
        next) t=600 ;; # only oly_next ends a phase
        *) fail "bad round \"$r\" (event:clock or event:next)" ;;
    esac
    send "set oly_introTime $t"
    send "set oly_practiceTime $t"
    send "set oly_roundTime $t"
    send "set oly_podiumTime $t"
    # counts before the round, so each wait sees this round's line
    for phase in intro practice active podium idle results; do
        case $phase in
            idle) eval "b_$phase=\$(count '^olympics: idle, ')" ;;
            results) eval "b_$phase=\$(count '^Olympics: results $e@')" ;;
            *) eval "b_$phase=\$(count '^Olympics: $phase $e \(')" ;;
        esac
    done
    # O-48: the announcer's phrases of the round (sent to everyone, logged)
    b_ann_intro=$(count "^Olympics: announce next_event ev_$e\$")
    b_ann_practice=$(count '^Olympics: announce practice$')
    b_ann_go=$(count '^Olympics: announce (go|go last_standing|get_ready)$')
    b_ann_end=$(count '^Olympics: announce (results|no_marks)$')
    b_von=$(count "^Olympics: view [a-z0-9]+ on $e\$")
    b_voff=$(count "^Olympics: view off $e\$")
    send "oly_event $e"
    wait_for "^Olympics: intro $e \\(" $((b_intro + 1)) "intro of $e (round)"
    # O-39: the solo view is set when the round starts (before the intro
    # line's respawns) and only for the events that have it
    if is_solo "$e"; then
        [ "$(count "^Olympics: view solo on $e\$")" -gt "$b_von" ] || fail "no solo view at the start of $e (O-39)"
    else
        [ "$(count "^Olympics: view [a-z0-9]+ on $e\$")" -eq "$b_von" ] || fail "$e set a view it does not have (O-39)"
    fi
    # oly_next ends the phase at once (O-11): two quick ones step from the
    # intro through practice to the competition, neither lost nor skipped
    [ "$driver" = next ] && { send "oly_next"; send "oly_next"; }
    for phase in practice active podium; do
        eval "want=\$((b_$phase + 1))"
        if [ "$driver" = next ] && [ "$phase" = podium ]; then
            # an elimination with nobody in it ends by itself, at once
            n=0
            while [ "$(count "^Olympics: podium $e \\(")" -lt "$want" ] && [ $n -lt 10 ]; do
                sleep 0.1
                n=$((n + 1))
            done
            [ "$(count "^Olympics: podium $e \\(")" -lt "$want" ] && send "oly_next"
        fi
        wait_for "^Olympics: $phase $e \\(" "$want" "$phase of $e"
    done
    wait_for "^Olympics: results $e@" $((b_results + 1)) "results of $e"
    # O-39: undone at the podium, so everyone is seen there
    if is_solo "$e"; then
        [ "$(count "^Olympics: view off $e\$")" -gt "$b_voff" ] || fail "the solo view of $e not undone at its podium (O-39)"
    fi
    # nobody is there for the next intro: the podium leaves the round idle
    # (oly_next is sent once: a second one on an idle round would start the
    # next event's intro)
    [ "$driver" = next ] && send "oly_next"
    n=0
    while [ "$(count "^olympics: idle, ")" -le "$b_idle" ]; do
        [ $n -lt $((wait_s * 2)) ] || fail "round of $e did not end idle after its podium"
        send "oly_status"
        sleep 0.5
        check_errors
        alive || fail "engine died after the podium of $e"
        n=$((n + 1))
    done
    [ "$(count "^Olympics: announce next_event ev_$e\$")" -gt "$b_ann_intro" ] ||
        fail "no announcement of $e at its intro (O-48: \"Olympics: announce next_event ev_$e\")"
    [ "$(count '^Olympics: announce practice$')" -gt "$b_ann_practice" ] || fail "no announcement of the practice of $e (O-48)"
    [ "$(count '^Olympics: announce (go|go last_standing|get_ready)$')" -gt "$b_ann_go" ] ||
        fail "no announcement of the start of $e (O-48)"
    [ "$(count '^Olympics: announce (results|no_marks)$')" -gt "$b_ann_end" ] ||
        fail "no announcement of the results of $e (O-48)"
    grep -E '^Olympics: announce ' "$log" | grep -v -E '^Olympics: announce [a-z0-9_]+( [a-z0-9_]+)*$' > "$tmp/err" &&
        fail "an announcement with a bad phrase: $(head -1 "$tmp/err")"
    echo "  $e: round ok ($driver)"
done

# O-49: every round of a station with targets logs the seed that shapes them,
# one for its practice (at the intro) and another for its competition; two
# rounds never share one (the moving targets take a new path each round)
seeds=$(sed -n -E 's/^Olympics: targets [a-z0-9]+ (practice|competition) seed ([0-9a-f]{8})$/\2/p' "$log")
[ -n "$seeds" ] || [ "$stations" = 0 ] || fail "no \"Olympics: targets <event> practice seed <hex>\" line (O-49)"
dup=$(printf '%s\n' "$seeds" | sed '/^$/d' | sort | uniq -d | head -1)
[ -z "$dup" ] || fail "two rounds' targets took the same seed $dup (O-49)"
[ -n "$seeds" ] && echo "  targets: $(printf '%s\n' "$seeds" | wc -l | tr -d ' ') round seeds, all different"

# O-40: every phase publishes its end in CS_OLY_CUR, for the HUD's
# countdown. oly_status prints what the clients have ("olympics: oly_cur
# "<configstring>" at <level.time>"): field 5 is the phase, 7 its end on the
# server clock, 8 a heat's "heat/heats/running".
# check_cur <event> <phase> <max ms left> [heat pattern]
check_cur() {
    b=$(count '^olympics: oly_cur ')
    send "oly_status"
    wait_for '^olympics: oly_cur ' $((b + 1)) "the published phase end of $1 ($2)"
    cl=$(grep '^olympics: oly_cur ' "$log" | tail -1)
    cs=$(printf '%s\n' "$cl" | sed -n 's/^olympics: oly_cur "\(.*\)" at -\{0,1\}[0-9]*$/\1/p')
    now=${cl##* at }
    ph=$(printf '%s\n' "$cs" | awk -F'\\' '{print $5}')
    end=$(printf '%s\n' "$cs" | awk -F'\\' '{print $7}')
    heat=$(printf '%s\n' "$cs" | awk -F'\\' '{print $8}')
    ev=$(printf '%s\n' "$cs" | awk -F'\\' '{print $1}')
    [ "$ev" = "$1" ] && [ "$ph" = "$2" ] || fail "oly_cur for $1 $2 says event \"$ev\", phase \"$ph\": $cl"
    case "$end" in ''|*[!0-9-]*) fail "oly_cur for $1 $2 has no phase end: $cl" ;; esac
    left=$((end - now))
    [ "$left" -gt 0 ] && [ "$left" -le "$3" ] || fail "oly_cur for $1 $2 ends in $left ms (want 1 to $3): $cl"
    if [ -n "$4" ]; then
        printf '%s\n' "$heat" | grep -q -E "^$4\$" || fail "oly_cur for $1 $2 has heat \"$heat\", want $4: $cl"
    else
        [ -z "$heat" ] || fail "oly_cur for $1 $2 has a heat \"$heat\": $cl"
    fi
    echo "  countdown: $1 $2 ends in ${left} ms${heat:+, heat $heat}"
}
for c in oly_introTime oly_practiceTime oly_roundTime oly_podiumTime; do send "set $c 600"; done
countdown_events="longjump sprint"
[ "$stations" = 0 ] && countdown_events=longjump  # the sprint needs its station
for e in $countdown_events; do
    b=$(count "^Olympics: intro $e \\(")
    send "oly_event $e"
    wait_for "^Olympics: intro $e \\(" $((b + 1)) "intro of $e (countdown)"
    check_cur $e intro 600000
    send "oly_next"
    check_cur $e practice 600000
    send "oly_next"
    if [ $e = sprint ]; then
        # a heats competition: the heat's own clock, 3 s to GO (or the heat after it)
        check_cur $e active 60000 '[1-3]/3/[01]'
    else
        check_cur $e active 600000
    fi
    send "oly_next"
    check_cur $e podium 600000
done
to_idle "the countdown rounds"

gamestate "after the rounds"
# O-26: every round's marks are keyed with the physics it ran
grep "^Olympics: results " "$log" | grep -v -E "#r[0-9]+-$rules, " > "$tmp/err" &&
    fail "a round keyed without $rules: $(head -1 "$tmp/err")"

# O-18: oly_next on an idle round starts the next event of oly_playlist. Two
# events (both need no station): the first oly_next starts one of them, and
# after that round the next one starts the other.
send "set oly_playlist strafe rjhigh"
send "set oly_rotation playlist"
for c in oly_introTime oly_practiceTime oly_roundTime oly_podiumTime; do send "set $c 600"; done
to_idle "the last round"
b=$(count "^Olympics: intro (strafe|rjhigh) \\(")
send "oly_next"
wait_for "^Olympics: intro (strafe|rjhigh) \\(" $((b + 1)) "intro of a playlist event after oly_next on an idle round"
first=$(sed -n -E 's/^Olympics: intro (strafe|rjhigh) \(.*/\1/p' "$log" | tail -1)
to_idle "$first"
b=$(count "^Olympics: intro (strafe|rjhigh) \\(")
send "oly_next"
wait_for "^Olympics: intro (strafe|rjhigh) \\(" $((b + 1)) "the next playlist event after oly_next on an idle round"
second=$(sed -n -E 's/^Olympics: intro (strafe|rjhigh) \(.*/\1/p' "$log" | tail -1)
[ -n "$first" ] && [ -n "$second" ] && [ "$first" != "$second" ] ||
    fail "oly_next on an idle round did not go on down oly_playlist (\"$first\", then \"$second\")"
echo "  playlist: oly_next from idle started $first, then $second"
to_idle "$second"

# O-38: a category in oly_playlist is its events, and the rotation skips an
# event made for the other physics: three oly_next on "plasma" play pcheight,
# pctime and pcledges under CPM, and never pctime under VQ3.
if [ "$stations" != 0 ]; then
    send "set oly_playlist plasma"
    got=""
    for i in 1 2 3; do
        b=$(count "^Olympics: intro pc[a-z]+ \\(")
        send "oly_next"
        wait_for "^Olympics: intro pc[a-z]+ \\(" $((b + 1)) "intro of a plasma event from the category playlist"
        ev=$(sed -n -E 's/^Olympics: intro (pc[a-z]+) \(.*/\1/p' "$log" | tail -1)
        got="${got:+$got }$ev"
        to_idle "$ev"
    done
    set -- $got
    if [ "$physics" = vq3 ]; then
        case " $got " in *" pctime "*) fail "oly_playlist plasma under vq3 played pctime ($got)" ;; esac
        case " $got " in *" pcheight "*) ;; *) fail "oly_playlist plasma under vq3 never played pcheight ($got)" ;; esac
        case " $got " in *" pcledges "*) ;; *) fail "oly_playlist plasma under vq3 never played pcledges ($got)" ;; esac
    else
        [ "$(printf '%s\n' "$@" | sort -u | tr '\n' ' ')" = "pcheight pcledges pctime " ] ||
            fail "oly_playlist plasma under cpm played \"$got\", wanted pcheight, pctime and pcledges"
    fi
    echo "  playlist: category plasma under $physics played $got"
fi
send "reset oly_playlist"
send "reset oly_rotation"
gamestate "after the playlist"

# serverstartup from server.cfg must not have loaded another map (O-15), nor
# a config that loads one itself
grep "^Server: " "$log" | grep -v -x "Server: oly_stadium" > "$tmp/err" &&
    fail "serverstartup or a config loaded another map over the command line's: $(head -1 "$tmp/err")"

# O-36: the range each bot mark must fall in, one line per mark: name, low,
# high, in the log's units (ms for times; thousandths of a metre, a m/s, a
# point or a hit otherwise), then what the bots score. A limit the rules set
# (10 points, 8 levels, 24 to 200 m) is the rule's; the others leave a margin
# of about 15 % or more round what the bots score under CPM and VQ3.
bot_bounds='
longjump_nostation  4000   8000    6.75 m: take-off to landing at full speed, about 220 u
longjump            3500   7500    4.5-6.3 m: a skill 1 bot takes off up to 2 m early
sprint              8500   12000   10.17-10.2 s: 100 m at 320 u/s
hurdles             8500   12000   10.0 s: a cleared hurdle costs no speed
padjump             45000  68000   56.09 m: no air strafe, always the same
run                 17500  24000   20.6 s: 200 m round the east bend, lanes 1-4 middle
bhopcurve           17500  24000   20.6 s: 207 m S through 10 gates
slalom              14000  19500   16.7-16.8 s: 140 m weaving through 10 gates
iceline             8300   12000   9.8-9.9 s: 100 m on ice from the concrete mat
slidelap            30000  43000   35.7-36.3 s VQ3, 35.8 s CPM: 1278 m round the stadium, 21 gates, slide-strafing to 1100 u/s on the slide floor (O-44b)
tunnelplasma        40000  135000  112.5-115.7 s VQ3, 51.6-55.2 s CPM (8 ms steps since O-53): 1278 m in the tunnel, plasma boost, climbing the 4 steps
tunnelrocket        34000  70000   58.7-59.0 s VQ3, 46.6-48.3 s CPM (O-53): a rocket jump at every landing, straight up at the steps
tunnelbfg           37000  72000   53.7-61.6 s VQ3, 44.3-49.6 s CPM (O-53): as the rocket bot, with the BFG
bfgtube             30000  65000   37.3-41.8 s VQ3, 44.5-47.7 s CPM (O-58): 758 m of tube, 42 gates, a BFG jump at every landing
flickrail           12000  60000   13.9-30 s: 10 targets, a 1.5 s reload between shots
flyingtarget        0      40000   hits in 30 s, a rocket each 0.8 s at best
raildist            24000  200000  24 m to 200 m
lgtrack             1      100000  some of the 10 s on target
runrail             27000  45000   32.0-35.1 s: 200 m in 20 s, 14 or 13 of 18 hit (one rail each 1.5 s), 3 s per one left
circlejump          4000   8000    5.8-6.3 m: a plain standing jump, 6.75 m at most
rampjump            7000   16000   9.5-11.7 m: from a 6 m edge at running speed
trampoline          1000   10000   1 to 10 points
drop                6000   11000   7.0-7.4 s (jumpsim, O-59): runs off each dome at the next top, steering the fall onto it
halfpipe            26000  42000   31.9 m VQ3, 32.8-35.2 m CPM (slidesim: 34.6 VQ3, 34.7 CPM; O-55): slide-strafing on the walkable part, letting go up the walls
rjlong              9000   14500   11.1 m VQ3, 12.1 m CPM: one rocket from standing, back to the field
rjtunnel            15000  31000   18.2 m/s VQ3, 26.1 m/s CPM: a rocket jump at each landing, 5 rockets
pcledges            8500   14000   11.1-11.3 s VQ3, 10.1-10.3 s CPM: 6 floors, each hole at the first try
strafe              19000  30000   23.4-24.1 m/s VQ3, 25.0-25.8 m/s CPM (8 ms steps since O-53; 29.5 and 28.2-29.8 before): strafe hops along the longest flat way (O-51)
rjhigh              6500   12000   8.6 m VQ3, 9.6 m CPM: jump and a rocket straight down
strafejump          20000  30000   24.6 m/s VQ3, 24.7 m/s CPM (8 ms steps since O-53; 32.5 before): strafe hops down the lane from the flag
platforms           1000   100000  1 to 100 platforms: the first landing ends the step (100 in a whole round)
obstacles           14000  21500   17.2-17.3 s VQ3, 16.9-17.0 s CPM: 116 m, steps, gaps, beam, crouched tunnel
icecircuit          22000  32000   26.1-26.2 s: slides gate to gate at up to 300 u/s
bobsleigh           20000  42000   27.3 s VQ3, 24.2 s CPM in bobsim (O-57): 718 m down the ice chute, strafing to 1100 u/s; a fall into the lava costs a few seconds
icefall             1      90001   ms lasted: up to the 90 s round
rocketmove          30000  100000  first marks 50-60 points, best 60-80: rockets led at the moving target
rjdouble            9000   17000   11.1-11.5 m VQ3, 13.2-13.7 m CPM: a rocket down, the second at the wall near the top
pcheight            9000   90000   11.2 m VQ3 (the plasma only slows the fall), 74.4 m CPM (past the wall top)
pctime              3000   6000    3.8 s CPM (not played under VQ3): a plasma climb straight up the wall
gjlong              15000  31000   19.4 m VQ3, 25.0 m CPM: a grenade on the line, a run to be over it as it goes off
gjplatform          7000   11500   8.7 s CPM, 8.9 s VQ3: a grenade at the foot of each face, a jump over it
rpcombo             6000   10500   7.9 s CPM (out of reach under VQ3): a rocket jump over the strip, rocket and plasma up the wall
stackwall           60000  140000  72.7-114.5 m/s CPM, 79.7-117.1 m/s VQ3 (O-56): 7 (CPM) or 8 (VQ3) rockets at rocket speed, all at the wall at once
stackramp           25000  180000  37.0-107.5 m CPM, 41.1-67.9 m VQ3 (O-56): the same stack at the 45 degree ramp
'
# in_bounds name value...: every value is in name's range (a name not in the
# table fails)
in_bounds() {
    bound_name=$1
    shift
    printf '%s\n' "$bot_bounds" | awk -v b="$bound_name" -v vals="$*" '
        $1 == b { found = 1; n = split(vals, v, " "); if (n == 0) exit 1
                  for (i = 1; i <= n; i++) if (v[i] + 0 < $2 + 0 || v[i] + 0 > $3 + 0) exit 1 }
        END { if (!found) exit 1 }'
}
bounds() { printf '%s\n' "$bot_bounds" | awk -v b="$1" '$1 == b { print $2 "-" $3 }'; }
# O-40: board_check <what> <awk test>: the scoreboard a client gets with
# "score" (oly_board prints it) passes the test. Fields split by backslashes:
# $2 flags, $3 record, $5 legs, $6 the leg under way, rows from $7, each
# "place client mark pb team medal [points...]".
board_check() {
    b=$(count '^olympics: board ')
    send "oly_board"
    wait_for '^olympics: board ' $((b + 1)) "the scoreboard ($1)"
    board=$(grep '^olympics: board ' "$log" | tail -1 | sed -n 's/^olympics: board "\(.*\)"$/\1/p')
    printf '%s\n' "$board" | awk -F'\\' "$2" || fail "the scoreboard ($1) is wrong: $(printf '%s' "$board" | tr '\\' '/')"
    printf '  board: %s: %s\n' "$1" "$board"  # not echo: it would read the board's "\0" as a NUL
}

if [ -n "$SMOKE_BOT" ]; then
    # O-47: a player's oly_event, refused to a non-admin, run for one who
    # logged in with oly_login (oly_adminPassword). A bot stands in for the
    # player: oly_botcmd hands it the command, which takes a player's path.
    b_begin=$(count "^ClientBegin:")
    send "addbot sarge 1"
    wait_for "^ClientBegin:" $((b_begin + 1)) "a bot to try the admin commands"
    adm=$(sed -n 's/^ClientBegin: \([0-9]*\)$/\1/p' "$log" | tail -1)
    b_intro=$(count "^Olympics: intro longjump \\(")
    b_ref=$(count "^OlyAdmin: $adm \".*\" refused: oly_event longjump, not an admin\$")
    send "oly_botcmd $adm oly_event longjump"
    wait_for "^OlyAdmin: $adm \".*\" refused: oly_event longjump, not an admin\$" $((b_ref + 1)) "a non-admin's oly_event refused"
    sleep 0.5
    [ "$(count "^Olympics: intro longjump \\(")" -eq "$b_intro" ] || fail "a non-admin's oly_event changed the event"
    send "set oly_adminPassword smoke-pass"
    b_wrong=$(count "^OlyAdmin: $adm \".*\" refused: wrong oly_login password\$")
    send "oly_botcmd $adm oly_login not-it"
    wait_for "^OlyAdmin: $adm \".*\" refused: wrong oly_login password\$" $((b_wrong + 1)) "a wrong oly_login refused"
    sleep 2.2  # a wrong password holds the next try for 2 s
    b_in=$(count "^OlyAdmin: $adm \".*\" logged in with oly_login\$")
    send "oly_botcmd $adm oly_login smoke-pass"
    wait_for "^OlyAdmin: $adm \".*\" logged in with oly_login\$" $((b_in + 1)) "oly_login with the password"
    b_ran=$(count "^OlyAdmin: $adm \".*\": oly_event longjump\$")
    send "oly_botcmd $adm oly_event longjump"
    wait_for "^OlyAdmin: $adm \".*\": oly_event longjump\$" $((b_ran + 1)) "the admin's oly_event in the log"
    wait_for "^Olympics: intro longjump \\(" $((b_intro + 1)) "intro of longjump from an admin's oly_event"
    send "set oly_adminPassword \"\""
    send "kick allbots"
    echo "  admin: a non-admin's oly_event refused, oly_login, the admin's oly_event ran (O-47)"
fi

if [ -n "$SMOKE_BOT" ]; then
    # O-50: the chat commands ("!vote strafe" in say). A bot says them
    # (oly_botcmd <n> say ...); with oly_voteBots 1 it votes and counts, so
    # alone its vote is the majority. Lines that name a command but carry
    # anything not allowed are refused and change nothing; a command is
    # swallowed (no "say:" line), an unknown "!word" is ordinary chat.
    for c in oly_introTime oly_practiceTime oly_roundTime oly_podiumTime; do send "set $c 600"; done
    b_intro=$(count "^Olympics: intro longjump \\(")
    send "oly_event longjump"
    wait_for "^Olympics: intro longjump \\(" $((b_intro + 1)) "intro of longjump (chat commands)"
    b_begin=$(count "^ClientBegin:")
    send "addbot sarge 1"
    wait_for "^ClientBegin:" $((b_begin + 1)) "a bot for the chat commands"
    v=$(sed -n 's/^ClientBegin: \([0-9]*\)$/\1/p' "$log" | tail -1)
    b_strafe=$(count "^Olympics: intro strafe \\(")
    b_other=$(count "^Olympics: intro (strafe|rjhigh) \\(")
    b_vote=$(count "^OlyVote: ")
    # oly_voteBots 0: the command is read, but a bot calls no vote
    send "set oly_voteBots 0"
    b_read=$(count "^OlyChat: $v !vote strafe\$")
    send "oly_botcmd $v say !vote strafe"
    wait_for "^OlyChat: $v !vote strafe\$" $((b_read + 1)) "a bot's !vote read"
    send "set oly_voteBots 1"
    sleep 4.2  # the client's command rate is full again (3 at once, one per 2 s)
    b_bad=$(count "^OlyChat: $v !vote refused, bad arguments\$")
    send "oly_botcmd $v say \"!vote strafe;oly_event rjhigh\""
    send "oly_botcmd $v say \"!vote %s%n%n\""
    send "oly_botcmd $v say \"!VOTE ^1strafe\""
    wait_for "^OlyChat: $v !vote refused, bad arguments\$" $((b_bad + 3)) "three malformed !vote refused"
    b_fast=$(count "^OlyChat: $v !h refused, too fast\$")
    send "oly_botcmd $v say !h"
    wait_for "^OlyChat: $v !h refused, too fast\$" $((b_fast + 1)) "a fourth command at once refused, too fast"
    b_say=$(count "^say: .*: !foo bar\$")
    send "oly_botcmd $v say !foo bar"
    wait_for "^say: .*: !foo bar\$" $((b_say + 1)) "an unknown !foo passed on as chat"
    sleep 0.5
    [ "$(count "^OlyVote: ")" -eq "$b_vote" ] || fail "a refused !vote called a vote: $(grep '^OlyVote: ' "$log" | tail -1)"
    [ "$(count "^Olympics: intro (strafe|rjhigh) \\(")" -eq "$b_other" ] || fail "a refused !vote changed the event"
    [ "$(count "^say: .*!(vote|VOTE|h)( |\$)")" -eq 0 ] || fail "a chat command went on to the chat"
    sleep 2.1  # one more command allowed
    send "oly_botcmd $v say !VOTE Strafe"
    wait_for "^OlyVote: $v called strafe \\(now\\)\$" 1 "the bot's !vote strafe called"
    wait_for "^OlyVote: passed strafe now " 1 "the vote for strafe passed"
    wait_for "^Olympics: intro strafe \\(" $((b_strafe + 1)) "intro of strafe from a vote"
    [ "$(count "^Olympics: intro rjhigh \\(")" -eq "$((b_other - b_strafe))" ] || fail "a refused !vote ran oly_event"
    send "set oly_voteBots 0"
    send "kick allbots"
    echo "  chat: !vote with bad arguments refused (3), too fast refused, !foo is chat, !vote strafe passed (O-50)"
fi

if [ -n "$SMOKE_BOT" ] && [ "$stations" = 0 ]; then
    # O-22: the long jump on a map with no station. From standing anywhere,
    # at most oly_runUp of run-up, one jump, measured from the take-off to
    # the landing at the same height. The pilot picks a flat, clear way to
    # run (the lobby: spawns face its edge) and jumps before the run-up ends.
    [ -n "$SMOKE_BOT_PILOT" ] && send "set oly_botPilot $SMOKE_BOT_PILOT"
    for c in oly_introTime oly_practiceTime oly_roundTime oly_podiumTime; do send "set $c 600"; done
    b_intro=$(count "^Olympics: intro longjump \\(")
    b_begin=$(count "^ClientBegin:")
    send "oly_event longjump"
    wait_for "^Olympics: intro longjump \\(" $((b_intro + 1)) "intro of longjump (bots, no station)"
    send "addbot sarge 1"
    send "addbot grunt 1"
    wait_for "^ClientBegin:" $((b_begin + 2)) "two bots in the Olympics round"
    b_active=$(count "^Olympics: active longjump \\(")
    send "oly_next"
    send "oly_next"
    wait_for "^Olympics: active longjump \\(" $((b_active + 1)) "competition with the bots (no station)"
    jump='^Olympics: mark longjump active [0-9]+ (Sarge|Grunt)$'
    wait_s=30
    wait_for "$jump" 2 "long jump mark from the bots without a station (O-22)"
    wait_s=20
    grep -E "$jump" "$log" | grep -q "Sarge" && grep -E "$jump" "$log" | grep -q "Grunt" ||
        fail "a long jump mark from each bot without a station: $(grep -E "$jump" "$log" | tr '\n' ' ')"
    in_bounds longjump_nostation $(grep -E "$jump" "$log" | awk '{ print $5 }') ||
        fail "a bot's long jump mark without a station is out of $(bounds longjump_nostation): $(grep -E "$jump" "$log" | tr '\n' ' ')"
    echo "  bots: long jump marks without a station $(grep -E "$jump" "$log" | awk '{ printf "%s %.2f m ", $6, $5 / 1000 }')"
    send "oly_next"
    send "kick allbots"
elif [ -n "$SMOKE_BOT" ]; then
    # O-12: two bots join an Olympics round and the admin readies everyone
    # (allready, as two humans pressing F3). With a 1 s warmup countdown, a
    # stock race server would map_restart: the game initializes again, which
    # ends the round with no medals. Olympics must not, and the round goes on.
    send "set g_doWarmup 1"
    send "set g_warmup 1"
    send "set g_warmupDelay 0"
    [ -n "$SMOKE_BOT_PILOT" ] && send "set oly_botPilot $SMOKE_BOT_PILOT"
    for c in oly_introTime oly_practiceTime oly_roundTime oly_podiumTime; do send "set $c 600"; done
    inits=$(count "^------- Game Initialization -------")
    b_intro=$(count "^Olympics: intro longjump \\(")
    b_begin=$(count "^ClientBegin:")
    send "oly_event longjump"
    wait_for "^Olympics: intro longjump \\(" $((b_intro + 1)) "intro of longjump (bots)"
    send "addbot sarge 1"
    send "addbot grunt 1"
    wait_for "^ClientBegin:" $((b_begin + 2)) "two bots in the Olympics round"
    send "allready"
    sleep 4
    check_errors
    [ "$(count "^------- Game Initialization -------")" -eq "$inits" ] ||
        fail "ready-up restarted the map in Olympics (map_restart)"
    b_status=$(count "^olympics: intro, event longjump, ")
    send "oly_status"
    wait_for "^olympics: intro, event longjump, " $((b_status + 1)) "the round going on after ready-up"
    b_active=$(count "^Olympics: active longjump \\(")
    send "oly_next"
    send "oly_next"
    wait_for "^Olympics: active longjump \\(" $((b_active + 1)) "competition with the bots"
    gamestate "after ready-up with bots"
    echo "  bots: all ready, no map_restart, the round went on"

    # O-13: the bots run the events. A pilot in the game module drives them
    # through the players' rules: armed standing still at the start, the run,
    # one jump before the line, the landing in the pit; the game judges it.
    # Each bot's jump is announced like a player's (O-14: a log line, and
    # chat to each client), and the results rank them.
    # Bots have no Steam id and no cl_guid: nothing is saved for them.
    jump='^Olympics: mark longjump [a-z]+ [0-9]+ (Sarge|Grunt)$'
    wait_s=30
    wait_for "$jump" 2 "long jump mark from the bots (oly_botPilot)"
    grep -E "$jump" "$log" | grep -q "Sarge" && grep -E "$jump" "$log" | grep -q "Grunt" ||
        fail "a long jump mark from each bot: $(grep -E "$jump" "$log" | tr '\n' ' ')"
    # O-22: a skill 1 bot takes off up to 2 m early (never late: no fouls), so
    # the marks are sensible and not all the same. The take-off moves in whole
    # frames, so two marks can match: the bots jump on until two differ.
    n=0
    while [ "$(grep -E "$jump" "$log" | awk '{ print $5 }' | sort -u | wc -l)" -lt 2 ]; do
        check_errors
        alive || fail "engine died waiting for the bots' long jumps"
        n=$((n + 1))
        [ $n -lt 400 ] ||
            fail "the bots' long jump marks are all the same, no take-off error by skill (O-22): $(grep -E "$jump" "$log" | tr '\n' ' ')"
        sleep 0.1
    done
    echo "  bots: long jump marks $(grep -E "$jump" "$log" | awk '{ printf "%s %.2f m ", $6, $5 / 1000 }')"
    in_bounds longjump $(grep -E "$jump" "$log" | awk '{ print $5 }') ||
        fail "a bot's long jump mark is out of $(bounds longjump): $(grep -E "$jump" "$log" | tr '\n' ' ')"
    # O-23: the run-up is free. The pilot hops down the runway (each hop
    # lands before the line) and jumps over the line; the take-off log line
    # counts the landings before it. Hops end no attempt and make no foul.
    takeoff='^Olympics: takeoff longjump [a-z]+ [1-9][0-9]* (Sarge|Grunt)$'
    grep -E "$takeoff" "$log" | grep -q "Sarge" && grep -E "$takeoff" "$log" | grep -q "Grunt" ||
        fail "no long jump after hops in the run-up from each bot (O-23): $(grep "^Olympics: takeoff" "$log" | tr '\n' ' ')"
    grep -E "^Olympics: foul longjump .* (Sarge|Grunt): " "$log" > "$tmp/err" &&
        fail "a bot's hops in the run-up made a foul (O-23): $(head -1 "$tmp/err")"
    echo "  bots: hops in the run-up $(grep -E "$takeoff" "$log" | awk '{ printf "%s %d ", $6, $5 }')"
    b_results=$(count "^Olympics: results longjump@.*, 2 players")
    send "oly_next"
    wait_for "^Olympics: results longjump@.*, 2 players" $((b_results + 1)) "long jump results with the two bots"
    # O-52: ghost replays. The bots' long jumps were recorded, and the best
    # is the event's demo run, in a ghost file of its own. In the next
    # practice of the long jump a ghost plays it at the venue and moves; in
    # the competition, with oly_ghost 1, there is none (2: a pacer, there too).
    grep -q -E "^Olympics: ghost saved demo longjump@[^ ]+ [0-9]+ [0-9]+ samples [0-9]+ bytes (Sarge|Grunt)$" "$log" ||
        fail "no demo ghost saved from the bots' long jumps (O-52)"
    ghostfile=$(find "$tmp/home" -path "*olympics/ghosts/longjump-*-bot.ghost" -size +0 2> /dev/null | head -1)
    [ -n "$ghostfile" ] || fail "no long jump ghost file in the homepath (O-52)"
    ghostbytes=$(wc -c < "$ghostfile" | tr -d ' ')
    [ "$ghostbytes" -le 65536 ] || fail "the long jump ghost file has $ghostbytes bytes, over 64 KB (O-52)"
    b_on=$(count "^Olympics: ghost on longjump demo [0-9]+$")
    b_practice=$(count "^Olympics: practice longjump \\(")
    send "oly_event longjump"
    send "oly_next"
    wait_for "^Olympics: practice longjump \\(" $((b_practice + 1)) "the long jump practice for the ghost"
    wait_for "^Olympics: ghost on longjump demo [0-9]+$" $((b_on + 1)) "a ghost in the long jump practice (O-52)"
    ghost_at() {
        b_st=$(count "^olympics: ghost longjump demo entity ")
        send "oly_ghost_status"
        wait_for "^olympics: ghost longjump demo entity " $((b_st + 1)) "oly_ghost_status"
        at=$(grep -E "^olympics: ghost longjump demo entity " "$log" | tail -1 | sed 's/.* at \([-0-9]* [-0-9]* [-0-9]*\),.*/\1/')
    }
    ghost_at; p1=$at
    sleep 1.2
    ghost_at; p2=$at
    sleep 1.2
    ghost_at; p3=$at
    [ "$p1" != "$p2" ] || [ "$p2" != "$p3" ] || fail "the ghost does not move: at $p1, $p2, $p3 (O-52)"
    grep -E "^olympics: ghost longjump demo entity ([0-9]+) " "$log" | tail -1 |
        awk '{ exit !($6 >= 64) }' || fail "the ghost is not a normal entity: $(grep "^olympics: ghost longjump" "$log" | tail -1)"
    echo "  ghost: demo run saved ($ghostbytes bytes), played in practice, at $p1 then $p2 then $p3"
    b_off=$(count "^Olympics: ghost off longjump$")
    b_active=$(count "^Olympics: active longjump \\(")
    send "oly_next"
    wait_for "^Olympics: active longjump \\(" $((b_active + 1)) "the long jump competition after the ghost"
    wait_for "^Olympics: ghost off longjump$" $((b_off + 1)) "the ghost gone in the competition with oly_ghost 1 (O-52)"
    b_none=$(count "^olympics: ghost none \\(oly_ghost 1, active\\)$")
    send "oly_ghost_status"
    wait_for "^olympics: ghost none \\(oly_ghost 1, active\\)$" $((b_none + 1)) "no ghost in the competition (O-52)"
    b_on=$(count "^Olympics: ghost on longjump demo [0-9]+$")
    send "set oly_ghost 2"
    wait_for "^Olympics: ghost on longjump demo [0-9]+$" $((b_on + 1)) "the ghost as a pacer with oly_ghost 2 (O-52)"
    b_off=$(count "^Olympics: ghost off longjump$")
    send "set oly_ghost 1"
    wait_for "^Olympics: ghost off longjump$" $((b_off + 1)) "the pacer gone with oly_ghost 1 again (O-52)"
    # an admin's clear empties the event's ghost files (the bots may save a new demo after it)
    b_clear=$(count "^Olympics: ghost clear longjump [1-9][0-9]* files$")
    send "oly_ghost_clear longjump"
    wait_for "^Olympics: ghost clear longjump [1-9][0-9]* files$" $((b_clear + 1)) "oly_ghost_clear longjump (O-52)"
    echo "  ghost: none in the competition (oly_ghost 1), a pacer with oly_ghost 2, cleared with oly_ghost_clear"
    send "oly_next"
    # the sprint: held behind the line, GO, a run through the finish
    b_active=$(count "^Olympics: active sprint \\(")
    send "oly_event sprint"
    send "oly_next"
    send "oly_next"
    wait_for "^Olympics: active sprint \\(" $((b_active + 1)) "sprint with the bots"
    n=0
    while :; do
        send "oly_status"
        sleep 0.5
        check_errors
        alive || fail "engine died waiting for the bots' sprint"
        tail -5 "$log" | grep -q "^olympics: active, event sprint, .*, 2 marks" && break
        n=$((n + 1))
        [ $n -lt 50 ] || fail "no sprint time from the bots after 25s (oly_botPilot)"
    done
    b_results=$(count "^Olympics: results sprint@.*, 2 players")
    send "oly_next"
    wait_for "^Olympics: results sprint@.*, 2 players" $((b_results + 1)) "sprint results with the two bots"
    # O-40: the podium's board: both bots ranked 1st and 2nd with their
    # times, no team, no legs, no medal (bots take none)
    board_check "sprint podium" '{ if ($1 != 1 || $5 != 0 || NF != 8) exit 1
        for (i = 7; i <= 8; i++) { split($i, r, " "); if (r[1] != i - 6 || r[2] < 0 || r[3] !~ /^[0-9]+$/ || r[6] != 0) exit 1 } }'
    wait_s=20
    sed -n 's/^Olympics: 1 0 \([A-Za-z]*\) \([0-9]*\)$/\1 \2/p' "$log" | tail -1 > "$tmp/sprint"
    read -r who ms < "$tmp/sprint" || true
    in_bounds sprint "${ms:-0}" ||
        fail "sprint winner's time out of $(bounds sprint) ms: $(grep "^Olympics: 1 " "$log" | tail -1)"
    echo "  bots: sprint won by $who in $ms ms"
    # O-22: the hurdles. The pilot finds each hurdle ahead and jumps so the
    # top of the jump is over it; a time means every hurdle was cleared
    # (hitting one stops the bot) through the finish.
    b_active=$(count "^Olympics: active hurdles \\(")
    send "oly_event hurdles"
    send "oly_next"
    send "oly_next"
    wait_for "^Olympics: active hurdles \\(" $((b_active + 1)) "hurdles with the bots"
    n=0
    while :; do
        send "oly_status"
        sleep 0.5
        check_errors
        alive || fail "engine died waiting for the bots' hurdles"
        tail -5 "$log" | grep -q "^olympics: active, event hurdles, .*, 2 marks" && break
        n=$((n + 1))
        [ $n -lt 60 ] || fail "no hurdles time from each bot after 30s (O-22)"
    done
    b_results=$(count "^Olympics: results hurdles@.*, 2 players")
    send "oly_next"
    wait_for "^Olympics: results hurdles@.*, 2 players" $((b_results + 1)) "hurdles results with the two bots"
    awk '/^Olympics: results hurdles@/ { n = 0; t = ""; next } /^Olympics: [12] 0 / && n < 2 { t = t $4 " " $5 " ms "; n++ } END { print t }' "$log" > "$tmp/hurdles"
    awk '{ exit NF < 6 }' "$tmp/hurdles" && in_bounds hurdles $(awk '{ for (i = 2; i <= NF; i += 3) print $i }' "$tmp/hurdles") ||
        fail "the bots' hurdles times are out of $(bounds hurdles) ms: $(cat "$tmp/hurdles")"
    echo "  bots: hurdles $(cat "$tmp/hurdles")"
    # O-22: the jump pad long jump. The pilot runs onto the pad and does not
    # jump; the pad throws the bot into the pit, and the line measures it.
    pad='^Olympics: mark padjump [a-z]+ [0-9]+ (Sarge|Grunt)$'
    b_active=$(count "^Olympics: active padjump \\(")
    send "oly_event padjump"
    send "oly_next"
    send "oly_next"
    wait_for "^Olympics: active padjump \\(" $((b_active + 1)) "jump pad long jump with the bots"
    wait_s=30
    wait_for "$pad" 2 "jump pad long jump mark from the bots (O-22)"
    wait_s=20
    grep -E "$pad" "$log" | grep -q "Sarge" && grep -E "$pad" "$log" | grep -q "Grunt" ||
        fail "a jump pad long jump mark from each bot: $(grep -E "$pad" "$log" | tr '\n' ' ')"
    in_bounds padjump $(grep -E "$pad" "$log" | awk '{ print $5 }') ||
        fail "a bot's jump pad long jump mark is out of $(bounds padjump): $(grep -E "$pad" "$log" | tr '\n' ' ')"
    echo "  bots: jump pad long jump marks $(grep -E "$pad" "$log" | awk '{ printf "%s %.2f m ", $6, $5 / 1000 }')"
    send "oly_next"
    # O-29: the courses with a pilot. Armed standing in the start box, the
    # bots head for each gate's middle and on to the finish, never jumping
    # (the 200 m fouls a jump): a time from each, in a range that a missed
    # gate (a foul, or +2 s in the slalom) or a pole touched would leave
    # (bot_bounds). O-44: the slide lap's bot strafes on the slick floor
    # (O-44b: a slide floor, pmove_SlickAccel 4 for its round)
    # round 21 checkpoints; a lap takes it under a minute, so it gets two.
    # O-45: the tunnel races, one lap of the tunnel under the slide lap
    # through the same 21 checkpoints and up its four 4 m steps: rocket and
    # BFG bots jump at every landing and straight up at a step's face; the
    # plasma bot boosts (back turned, firing at the floor behind its feet)
    # and plasma climbs each step. Up to 100 s a lap under VQ3, so they get
    # 150 s. Not in the Steam run: its configs are what it tests, and the
    # three laps would add about 3 minutes to it.
    # O-51: the obstacle course (jumps at step faces and gap edges, crouches
    # in the tunnel) and the ice circuit (velocity steering on the ice).
    course_events="run bhopcurve slalom iceline slidelap"
    # O-57: the bobsleigh (the bots follow the chute's path; about 30 s a run).
    [ -z "$steam" ] && course_events="$course_events obstacles icecircuit bobsleigh $tunnel_events"
    for e in $course_events; do
        case $e in slidelap | bobsleigh) course_wait=240 ;; tunnel* | bfgtube) course_wait=300 ;; *) course_wait=80 ;; esac
        b_active=$(count "^Olympics: active $e \\(")
        send "oly_event $e"
        send "oly_next"
        send "oly_next"
        wait_for "^Olympics: active $e \\(" $((b_active + 1)) "$e with the bots (O-29)"
        n=0
        while :; do
            send "oly_status"
            sleep 0.5
            check_errors
            alive || fail "engine died waiting for the bots' $e"
            tail -5 "$log" | grep -q "^olympics: active, event $e, .*, 2 marks" && break
            n=$((n + 1))
            [ $n -lt $course_wait ] || fail "no $e time from each bot after $((course_wait / 2))s (O-29, O-44, O-45)"
        done
        b_results=$(count "^Olympics: results $e@.*, 2 players")
        send "oly_next"
        wait_for "^Olympics: results $e@.*, 2 players" $((b_results + 1)) "$e results with the two bots"
        awk -v e="$e" 'index($0, "Olympics: results " e "@") == 1 { n = 0; t = ""; next } /^Olympics: [12] 0 / && n < 2 { t = t $4 " " $5 " ms "; n++ } END { print t }' "$log" > "$tmp/course"
        awk '{ exit NF < 6 }' "$tmp/course" && in_bounds "$e" $(awk '{ for (i = 2; i <= NF; i += 3) print $i }' "$tmp/course") ||
            fail "the bots' $e times are out of $(bounds "$e") ms: $(cat "$tmp/course")"
        echo "  bots: $e $(cat "$tmp/course")"
    done
    # O-32: the aim events with a pilot. A bot walks onto the shooting spot,
    # stands still to start, turns and looks up or down (O-34) to each of its
    # targets and fires once aimed, with an aim error by skill. Run and rail
    # (O-42): it runs the 200 m lane shooting the targets it can see as it
    # goes, turning round for the glass-cased ones once past them; the
    # reload leaves 4 or 5 of the 18 up at the finish.
    # O-34: in flyingtarget it shoots rockets, led by their flight, so the
    # proximity fuse runs in the game; O-51: and in rocketmove, at the
    # moving target.
    wait_s=45
    aim_events="flickrail raildist lgtrack runrail flyingtarget"
    [ -z "$steam" ] && aim_events="$aim_events rocketmove"
    for aim in $aim_events; do
        mark="^Olympics: mark $aim active [0-9]+ (Sarge|Grunt)\$"
        b_mark=$(count "$mark")
        b_active=$(count "^Olympics: active $aim \\(")
        send "oly_event $aim"
        send "oly_next"
        send "oly_next"
        wait_for "^Olympics: active $aim \\(" $((b_active + 1)) "$aim with the bots"
        wait_for "$mark" $((b_mark + 1)) "a $aim mark from a bot (O-32)"
        in_bounds "$aim" "$(grep -E "$mark" "$log" | tail -1 | awk '{ print $5 }')" ||
            fail "a bot's $aim mark is out of $(bounds "$aim"): $(grep -E "$mark" "$log" | tail -1)"
        echo "  bots: $aim $(grep -E "$mark" "$log" | tail -1 | awk '{ print $6, $5 }')"
        # O-49: the bots shot this round's own path; practice had another
        p=$(sed -n -E "s/^Olympics: targets $aim practice seed ([0-9a-f]{8})\$/\\1/p" "$log" | tail -1)
        c=$(sed -n -E "s/^Olympics: targets $aim competition seed ([0-9a-f]{8})\$/\\1/p" "$log" | tail -1)
        [ -n "$p" ] && [ -n "$c" ] && [ "$p" != "$c" ] ||
            fail "$aim: no practice and competition seeds of its own (O-49): \"$p\" \"$c\""
        if is_solo "$aim"; then
            # O-39: during the round both bots are hidden from each other;
            # the podium shows everyone again
            b_status=$(count "^olympics: active, event $aim, .*, view solo, 2 hidden\$")
            send "oly_status"
            wait_for "^olympics: active, event $aim, .*, view solo, 2 hidden\$" $((b_status + 1)) \
                "both bots hidden from each other in $aim (O-39)"
            b_voff=$(count "^Olympics: view off $aim\$")
            send "oly_next"
            wait_for "^Olympics: view off $aim\$" $((b_voff + 1)) "the solo view of $aim undone at its podium (O-39)"
            b_status=$(count "^olympics: podium, event $aim, ")
            send "oly_status"
            wait_for "^olympics: podium, event $aim, " $((b_status + 1)) "status of the $aim podium"
            grep -E "^olympics: podium, event $aim, " "$log" | tail -1 | grep -q "view" &&
                fail "a view left on at the $aim podium (O-39): $(grep -E "^olympics: podium, event $aim, " "$log" | tail -1)"
            echo "  bots: $aim solo view, both hidden, shown at the podium"
            continue
        fi
        send "oly_next"
    done
    # O-30: the movement jumps. The pilots walk from the spawns to the start
    # flag and stand still to arm. Circle jump: a plain run of 2 m and a jump
    # at the line; ramp jump: up the ramp, a jump near its top edge;
    # trampolines: onto the first pad, then steer each throw onto the next
    # pad and the last onto the target; drop: walk off toward the next
    # platform and steer down onto it (falls hurt here).
    wait_s=60
    # O-55: the halfpipe: from the deck across the line at 45 degrees, then
    # slide-strafing wall to wall down the pipe (about 30 s), letting go in
    # the air; a mark at the finish line
    for mj in circlejump rampjump trampoline drop halfpipe; do
        mark="^Olympics: mark $mj active [0-9]+ (Sarge|Grunt)\$"
        b_mark=$(count "$mark")
        b_active=$(count "^Olympics: active $mj \\(")
        send "oly_event $mj"
        send "oly_next"
        send "oly_next"
        wait_for "^Olympics: active $mj \\(" $((b_active + 1)) "$mj with the bots"
        wait_for "$mark" $((b_mark + 1)) "a $mj mark from a bot (O-30)"
        in_bounds "$mj" "$(grep -E "$mark" "$log" | tail -1 | awk '{ print $5 }')" ||
            fail "a bot's $mj mark is out of $(bounds "$mj"): $(grep -E "$mark" "$log" | tail -1)"
        echo "  bots: $mj $(grep -E "$mark" "$log" | tail -1 | awk '{ print $6, $5 }')"
        send "oly_next"
    done
    # O-33: the team events. Two bots make one team (against the clock),
    # formed at the intro (log line "Olympics: team <event> 1 <names>").
    # Relay: two legs of the 100 m, the second bot released when the first
    # crosses the finish: about 2 x 10 s. Team trial: both run the bunny hop
    # curve, the time is the second one in: about 21 s. The team's time is
    # each member's mark, so both bots get the same one.
    wait_s=30
    for c in relay:18000:26000 teamtrial:19000:27000; do
        e=${c%%:*}
        lo=${c#*:}
        hi=${lo#*:}
        lo=${lo%%:*}
        b_team=$(count "^Olympics: team $e 1 ")
        b_active=$(count "^Olympics: active $e \\(")
        send "oly_event $e"
        wait_for "^Olympics: team $e 1 " $((b_team + 1)) "the team of $e formed (O-33)"
        grep -E "^Olympics: team $e 1 " "$log" | tail -1 | grep -q "Sarge" &&
            grep -E "^Olympics: team $e 1 " "$log" | tail -1 | grep -q "Grunt" ||
            fail "both bots in team 1 of $e: $(grep -E "^Olympics: team $e " "$log" | tail -1)"
        send "oly_next"
        send "oly_next"
        wait_for "^Olympics: active $e \\(" $((b_active + 1)) "$e with the bots (O-33)"
        n=0
        while :; do
            send "oly_status"
            sleep 0.5
            check_errors
            alive || fail "engine died waiting for the bots' $e"
            tail -5 "$log" | grep -q "^olympics: active, event $e, .*, 2 marks" && break
            n=$((n + 1))
            [ $n -lt 120 ] || fail "no $e team time for the bots after 60s (O-33)"
        done
        b_results=$(count "^Olympics: results $e@.*, 2 players")
        send "oly_next"
        wait_for "^Olympics: results $e@.*, 2 players" $((b_results + 1)) "$e results with the two bots"
        awk -v e="$e" 'index($0, "Olympics: results " e "@") == 1 { n = 0; t = ""; next } /^Olympics: [12] 0 / && n < 2 { t = t $4 " " $5 " ms "; n++ } END { print t }' "$log" > "$tmp/team"
        awk -v lo="$lo" -v hi="$hi" '{ for (i = 2; i <= NF; i += 3) if ($i < lo + 0 || $i > hi + 0) exit 1; exit NF < 6 || $2 != $5 }' "$tmp/team" ||
            fail "the bots' $e team time is out of $lo-$hi ms, or not the same for both: $(cat "$tmp/team")"
        echo "  bots: $e team $(cat "$tmp/team")"
        # O-40: a team event's board: the teams flag, both bots in team 1, sharing 1st
        board_check "$e podium" '{ if ($2 % 2 != 1 || NF != 8) exit 1
            for (i = 7; i <= 8; i++) { split($i, r, " "); if (r[1] != 1 || r[5] != 1) exit 1 } }'
        send "oly_next"
    done
    # O-33: the pentathlon. Five legs in a row, each a round of its own; the
    # bots mark in the legs (rjlong's leg is not waited for). After the
    # fifth podium, the pentathlon's podium: each bot's mark is its points
    # summed (log lines "Olympics: points pentathlon <leg> <points> <total> <name>").
    penta="longjump hurdles circlejump flickrail rjlong"
    for leg in $penta; do echo "$leg $(count "^Olympics: intro $leg \\(")"; done > "$tmp/penta"
    b_pod=$(count "^Olympics: podium pentathlon \\(")
    send "oly_event pentathlon"
    wait_s=45
    for leg in $penta; do
        pi=$(awk -v l="$leg" '$1 == l { print $2 }' "$tmp/penta")
        wait_for "^Olympics: intro $leg \\(" $((pi + 1)) "pentathlon leg $leg"
        b_active=$(count "^Olympics: active $leg \\(")
        send "oly_next"
        send "oly_next"
        wait_for "^Olympics: active $leg \\(" $((b_active + 1)) "pentathlon leg $leg under way"
        if [ "$leg" != rjlong ]; then
            n=0
            while :; do
                send "oly_status"
                sleep 0.5
                check_errors
                alive || fail "engine died in the pentathlon's $leg"
                tail -5 "$log" | grep -q -E "^olympics: active, event $leg \\(pentathlon [1-5]/5\\), .*, [12] marks" && break
                n=$((n + 1))
                [ $n -lt 120 ] || fail "no mark from a bot in the pentathlon's $leg after 60s (O-33)"
            done
        fi
        b_lp=$(count "^Olympics: podium $leg \\(")
        send "oly_next"
        wait_for "^Olympics: podium $leg \\(" $((b_lp + 1)) "podium of the pentathlon's $leg"
        send "oly_next"
    done
    wait_for "^Olympics: podium pentathlon \\(" $((b_pod + 1)) "the pentathlon's podium"
    grep -q -E "^Olympics: results pentathlon@.*, 2 players" "$log" || fail "no pentathlon results for the two bots"
    for who in Sarge Grunt; do
        total=$(grep -E "^Olympics: points pentathlon [a-z]+ [0-9]+ [0-9]+ $who\$" "$log" | tail -1 | awk '{ print $6 }')
        mark=$(grep -E "^Olympics: mark pentathlon active [0-9]+ $who\$" "$log" | tail -1 | awk '{ print $5 }')
        hp=$(grep -E "^Olympics: points pentathlon hurdles [0-9]+ [0-9]+ $who\$" "$log" | tail -1 | awk '{ print $5 }')
        [ -n "$total" ] && [ "${total:-0}" -gt 0 ] && [ "${mark:-0}" = "$((total * 1000))" ] && [ "${hp:-0}" -gt 0 ] ||
            fail "$who's pentathlon: points $total, mark $mark, hurdles $hp (O-33)"
        echo "  bots: pentathlon $who $total points (hurdles $hp)"
    done
    # O-40: the pentathlon's board: five legs, at its own podium, each row's
    # points per leg summing to its mark (the total, in thousandths)
    board_check "pentathlon podium" '{ if ($5 != 5 || $6 != 5 || NF != 8) exit 1
        for (i = 7; i <= 8; i++) { n = split($i, r, " "); if (n != 11) exit 1; t = 0
            for (k = 7; k <= 11; k++) t += r[k]
            if (t <= 0 || t * 1000 != r[3]) exit 1 } }'
    send "oly_next"
    # O-36: the weapon events with a pilot (O-34 lets it look down). rjlong:
    # the bot walks to the flag, stands still to arm, turns its back to the
    # field, looks down, jumps and fires, and faces the field in the air.
    # rjtunnel: armed in the start box, it runs over the line and rocket
    # jumps (back turned, looking down) at every landing while its 5 rockets
    # last. pcledges (O-43): from the flag to the wall under each next hole,
    # stopped, a plasma climb through it, then forward onto the floor; up the
    # six floors to the top. O-51: every other event has a pilot too (the
    # game says "bad event" for one without); here the jump ones (strafe
    # hops, the rocket high jump, the colour platforms) and the other weapon
    # ones. Each bot's best mark in the results, in bot_bounds. The Steam run
    # keeps the O-36 three: its configs are what it tests.
    bot_events="$bot_weapon"
    [ -z "$steam" ] && bot_events="strafe rjhigh strafejump platforms $bot_weapon"
    [ -n "$steam" ] && bot_events="rjlong rjtunnel pcledges"
    for e in $bot_events; do
        b_active=$(count "^Olympics: active $e \\(")
        send "oly_event $e"
        send "oly_next"
        send "oly_next"
        wait_for "^Olympics: active $e \\(" $((b_active + 1)) "$e with the bots"
        n=0
        while :; do
            send "oly_status"
            sleep 0.5
            check_errors
            alive || fail "engine died waiting for the bots' $e"
            tail -5 "$log" | grep -q "^olympics: active, event $e, .*, 2 marks" && break
            n=$((n + 1))
            [ $n -lt 180 ] || fail "no $e mark from each bot after 90s (O-36, O-51)"
        done
        b_results=$(count "^Olympics: results $e@.*, 2 players")
        send "oly_next"
        wait_for "^Olympics: results $e@.*, 2 players" $((b_results + 1)) "$e results with the two bots"
        awk -v e="$e" 'index($0, "Olympics: results " e "@") == 1 { n = 0; t = ""; next } /^Olympics: [12] 0 / && n < 2 { t = t $4 " " $5 " "; n++ } END { print t }' "$log" > "$tmp/wpn"
        awk '{ exit NF < 4 }' "$tmp/wpn" && in_bounds "$e" $(awk '{ for (i = 2; i <= NF; i += 2) print $i }' "$tmp/wpn") ||
            fail "the bots' $e marks are out of $(bounds "$e"): $(cat "$tmp/wpn")"
        echo "  bots: $e $(cat "$tmp/wpn")"
    done
    # O-51: the ice platform. Each bot keeps to the middle and goes for the
    # other with the gauntlet; the round ends when one falls in, or the step
    # ends it after 20 s (the survivors' mark is the time lasted). Both get
    # a mark, in bot_bounds.
    if [ -z "$steam" ]; then
        b_active=$(count "^Olympics: active icefall \\(")
        b_results=$(count "^Olympics: results icefall@.*, 2 players")
        send "oly_event icefall"
        send "oly_next"
        send "oly_next"
        wait_for "^Olympics: active icefall \\(" $((b_active + 1)) "icefall with the bots"
        n=0
        while [ "$(count "^Olympics: results icefall@.*, 2 players")" -eq "$b_results" ] && [ $n -lt 40 ]; do
            sleep 0.5
            check_errors
            alive || fail "engine died waiting for the bots' icefall"
            n=$((n + 1))
        done
        [ "$(count "^Olympics: results icefall@.*, 2 players")" -gt "$b_results" ] || send "oly_next"
        wait_for "^Olympics: results icefall@.*, 2 players" $((b_results + 1)) "icefall results with the two bots"
        awk 'index($0, "Olympics: results icefall@") == 1 { n = 0; t = ""; next } /^Olympics: [12] [0-9] / && n < 2 { t = t $4 " " $5 " ms "; n++ } END { print t }' "$log" > "$tmp/ice"
        awk '{ exit NF < 6 }' "$tmp/ice" && in_bounds icefall $(awk '{ for (i = 2; i <= NF; i += 3) print $i }' "$tmp/ice") ||
            fail "the bots' icefall marks are out of $(bounds icefall) ms: $(cat "$tmp/ice")"
        echo "  bots: icefall $(cat "$tmp/ice")"
        send "oly_next"
    fi
    wait_s=20
    # no records, personal bests or medals for bots (the O-26 and O-35 steps
    # planted player files of their own)
    found=$(find "$tmp/home" -path "*olympics/*" -name "*.json" ! -path "*olympics/maps/*" \
        ! -name "$old_id.json" ! -name "$(basename "$mid_file")" 2> /dev/null | head -3)
    [ -z "$found" ] || fail "bot marks were saved: $found"
    echo "  bots: no records or personal bests saved"

    # O-21, as seen on Titan: in a long jump under way, bot_pause makes the
    # bots time out (a paused bot reads no server commands), and Sarge is
    # added again into the same round, in his old slot. A bot connects as a
    # spectator and its AI joins the game a moment later, so he joins a round
    # under way: in a free-format event he must play it, and jump.
    # O-14: a 40 s competition, so "30 seconds left" comes during it
    b_active=$(count "^Olympics: active longjump \\(")
    b_left=$(count "^Olympics: left longjump 30$")
    send "set oly_roundTime 40"
    send "oly_event longjump"
    send "oly_next"
    send "oly_next"
    wait_for "^Olympics: active longjump \\(" $((b_active + 1)) "long jump for the bot_pause step"
    b_out=$(count "^SV_DropClient: .*\\(Sarge\\).*timed out")
    send "set sv_timeout 2"
    send "set bot_pause 1"
    wait_for "^SV_DropClient: .*\\(Sarge\\).*timed out" $((b_out + 1)) "Sarge timing out under bot_pause"
    send "set bot_pause 0"
    send "set sv_timeout 200"
    joined='^ClientUserinfoChanged: [0-9]+ n\\Sarge\\t\\0\\'
    b_join=$(count "$joined")
    b_jump=$(grep -E "$jump" "$log" | grep -c "Sarge" || true)
    send "addbot sarge 1"
    wait_for "$joined" $((b_join + 1)) "Sarge back in the game"
    n=0
    while [ "$(grep -E "$jump" "$log" | grep -c "Sarge" || true)" -le "$b_jump" ]; do
        check_errors
        alive || fail "engine died waiting for the re-added bot's jump"
        n=$((n + 1))
        [ $n -lt 300 ] || fail "no long jump mark from Sarge, timed out and added again into the round (O-21)"
        sleep 0.1
    done
    echo "  bots: Sarge timed out under bot_pause, came back into the round and jumped"
    wait_s=30
    wait_for "^Olympics: left longjump 30$" $((b_left + 1)) "the \"30 seconds left\" log line (O-14)"
    wait_s=20
    echo "  bots: 30 seconds left, logged and not broadcast"
    send "set oly_roundTime 600"
    send "oly_next"

    # R-05: a client spawned twice in one server frame (both teleport bit
    # flips cancel, the spawn count steps by 2) made its cgame resend
    # raceinit/specresp every frame until the server dropped it for
    # flooding. Two game paths did it: heats going live by the clock
    # (everyone respawned, then placed for the heat) and a join during heats
    # (a race spawn, then a spectator spawn). ClientSpawn logs a second spawn
    # in one frame; neither path may make one. The phases run on the clock
    # here: admin commands run in one batch may spawn twice, and that is
    # allowed (the game sends the client one spawn).
    twice='^ClientSpawn: [0-9]+ again in the same frame \(R-05\)$'
    for c in oly_introTime oly_practiceTime; do send "set $c 1"; done
    sleep 0.5  # the game reads the cvars on its next frame, before the intro
    b_twice=$(count "$twice")
    b_active=$(count "^Olympics: active sprint \(")
    send "oly_event sprint"
    wait_for "^Olympics: active sprint \(" $((b_active + 1)) "sprint heats going live by the clock (R-05)"
    joined='^ClientUserinfoChanged: [0-9]+ n\\Doom\\t\\0\\'
    b_join=$(count "$joined")
    b_begin=$(count "^ClientBegin:")
    send "addbot doom 1"
    wait_for "$joined" $((b_join + 1)) "Doom joining the sprint heats (R-05)"
    wait_for "^ClientBegin:" $((b_begin + 1)) "Doom's ClientBegin during the heats (R-05)"
    sleep 1
    [ "$(count "$twice")" -eq "$b_twice" ] ||
        fail "a client spawned twice in one frame (R-05): $(grep -E "$twice" "$log" | tail -n +$((b_twice + 1)) | head -1)"
    echo "  bots: heats went live and Doom joined them, one spawn a frame (R-05)"
    send "kick doom"
    for c in oly_introTime oly_practiceTime; do send "set $c 600"; done
    sleep 0.5
    b_podium=$(count "^Olympics: podium sprint \(")
    send "oly_next"
    wait_for "^Olympics: podium sprint \(" $((b_podium + 1)) "podium of the R-05 sprint"

    # O-53: fair play. oly_testMarks saves the bots' marks (guid pool, cheats
    # or not). A long jump mark is saved with no review flags, its run log is
    # written and the server replays it (resim ok); with oly_testFlag a sprint
    # mark is saved flagged and kept on the board, under review; oly_review
    # from the server console lists it, clears it, sets it aside, restores it,
    # and refuses arguments that are not on its lists.
    send "set oly_testMarks 1"
    saved_lj='^OlyReview: saved longjump@[^ ]+ guid [0-9]+ (Sarge|Grunt)(\^7)? rank [0-9]+ flags -$'
    b_saved=$(count "$saved_lj")
    b_log=$(count '^OlyReview: run log olympics/runs/guid/longjump@')
    b_resim=$(count '^OlyReview: resim ok longjump@')
    b_active=$(count "^Olympics: active longjump \\(")
    send "oly_event longjump"
    send "oly_next"
    send "oly_next"
    wait_for "^Olympics: active longjump \\(" $((b_active + 1)) "long jump for the fair play step (O-53)"
    wait_s=40
    wait_for "$saved_lj" $((b_saved + 1)) "a bot's long jump saved with no flags (O-53)"
    wait_for '^OlyReview: run log olympics/runs/guid/longjump@' $((b_log + 1)) "a bot's long jump run log (O-53)"
    wait_for '^OlyReview: resim ok longjump@' $((b_resim + 1)) "the replay of a bot's long jump (O-53)"
    wait_s=20
    runlog=$(find "$tmp/home" -path "*olympics/runs/guid/longjump@*" -name "*.run" | head -1)
    [ -n "$runlog" ] && [ "$(head -c 6 "$runlog")" = OQLRUN ] || fail "no run log file for the bot's long jump (O-53)"
    echo "  fair play: $(grep -E "$saved_lj" "$log" | tail -1 | sed 's/^OlyReview: //'), $(wc -c < "$runlog" | tr -d ' ') byte run log"
    echo "  fair play: $(grep '^OlyReview: resim ok longjump@' "$log" | tail -1 | sed 's/^OlyReview: //; s/longjump@[^ ]* //')"
    send "oly_next"
    # a forced anomaly: flagged, saved and ranked all the same
    send "set oly_testFlag test"
    saved_sp='^OlyReview: saved sprint@[^ ]+ guid [0-9]+ (Sarge|Grunt)(\^7)? rank [0-9]+ flags test$'
    b_saved=$(count "$saved_sp")
    b_active=$(count "^Olympics: active sprint \\(")
    send "oly_event sprint"
    send "oly_next"
    send "oly_next"
    wait_for "^Olympics: active sprint \\(" $((b_active + 1)) "sprint for the fair play step (O-53)"
    wait_s=40
    wait_for "$saved_sp" $((b_saved + 1)) "a bot's sprint saved with the test flag (O-53)"
    wait_s=20
    send "set oly_testFlag \"\""
    board_check "a flagged record, under review (O-53)" '{ if (int($2 / 4) % 2 != 1 || $3 !~ /^[0-9]+$/) exit 1 }'
    b_list=$(count '^Sprint final, guid: [0-9]+ marks, [1-9][0-9]* under review ')
    send "oly_review list sprint guid"
    wait_for '^Sprint final, guid: [0-9]+ marks, [1-9][0-9]* under review ' $((b_list + 1)) "oly_review list (O-53)"
    wait_for '^ +1\. (Sarge|Grunt)(\^7)? .*under review: test$' 1 "oly_review list showing the mark under review: test (O-53)"
    b_ok=$(count '^OlyReview: console: ok sprint@[^ ]+ guid rank 1: .* \(flags cleared: test\)$')
    send "oly_review ok sprint 1 guid"
    wait_for '^OlyReview: console: ok sprint@[^ ]+ guid rank 1: .* \(flags cleared: test\)$' $((b_ok + 1)) "oly_review ok (O-53)"
    b_rej=$(count '^OlyReview: console: reject sprint@[^ ]+ guid rank 1: ')
    send "oly_review reject sprint 1 guid"
    wait_for '^OlyReview: console: reject sprint@[^ ]+ guid rank 1: ' $((b_rej + 1)) "oly_review reject (O-53)"
    b_lst=$(count '^  #1 (Sarge|Grunt)(\^7)? ')
    send "oly_review rejected sprint guid"
    wait_for '^  #1 (Sarge|Grunt)(\^7)? ' $((b_lst + 1)) "oly_review rejected lists the mark set aside (O-53)"
    b_res=$(count '^OlyReview: console: restore sprint@[^ ]+ guid #1: ')
    send "oly_review restore sprint 1 guid"
    wait_for '^OlyReview: console: restore sprint@[^ ]+ guid #1: ' $((b_res + 1)) "oly_review restore (O-53)"
    b_bad=$(count '^OlyReview: console refused: bad oly_review arguments$')
    send "oly_review ok ../../olympics 1"
    send "oly_review reject sprint 11"
    send "oly_review list sprint nobody"
    wait_for '^OlyReview: console refused: bad oly_review arguments$' $((b_bad + 3)) "oly_review refusing bad arguments (O-53)"
    grep -E '^OlyReview: resim mismatch ' "$log" > "$tmp/err" && fail "a bot's run did not replay: $(head -1 "$tmp/err")"
    echo "  fair play: flagged sprint mark kept under review; oly_review list, ok, reject, rejected, restore; bad arguments refused"
    send "set oly_testMarks 0"
    b_podium=$(count "^Olympics: podium sprint \\(")
    send "oly_next"
    wait_for "^Olympics: podium sprint \\(" $((b_podium + 1)) "podium of the fair play sprint"
    send "kick allbots"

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
if [ -n "$steam" ]; then
    # the real installs are read only: nothing in them may be newer than the run
    for d in "$QL_BASEPATH" "$sp"; do
        [ -n "$d" ] && [ -d "$d" ] || continue
        find "$d" -newer "$tmp/marker" -print 2> /dev/null | head -3 > "$tmp/err"
        [ -s "$tmp/err" ] && fail "the engine wrote into the real install $d: $(head -1 "$tmp/err")"
    done
fi
[ -n "$expect_fail" ] && { expect_fail=; fail "passed, but SMOKE_EXPECT_FAIL wanted a failure"; }
echo "SMOKE OK ($(($(date +%s) - started))s, $(echo $events | wc -w | tr -d ' ') events, $(echo $rounds | wc -w | tr -d ' ') rounds, $stations stations)"
