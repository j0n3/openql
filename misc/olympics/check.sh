#!/bin/sh
# Olympics verdict: game modules build, records regression test, stadium map
# builds without leaks, and a smoke test loads the map in a dedicated engine
# (no window), steps through every event and runs whole rounds, then again
# with the map's station file taken out, and with VQ3 physics (O-26). Run from anywhere:
#   misc/olympics/check.sh              (Q3MAP2, BSPC and QL_BASEPATH as in
#                                        build_stadium.sh: netradiant-custom's
#                                        q3map2 and mbspc by default)
#   SKIP_MAP=1 misc/olympics/check.sh   (no map build; the smoke uses the last pk3)
#   SKIP_SMOKE=1 misc/olympics/check.sh (no engine build, no smoke test)
#   SMOKE_BOT=0 misc/olympics/check.sh  (no bot step; by default it runs when
#                                        the pk3 has maps/oly_stadium.aas)
# The smoke test runs a third time with a planted error, to prove it can fail,
# then with the real Steam Quake Live configs (O-17; skipped without a Steam
# path), and once more with a planted bad Steam config, to prove that can fail.
# O-28: every event in the tables has a brief, rules (and howto) that fit the
# chat lines and, when it needs one, a station in the stadium's station file.
# Prints "OLYMPICS CHECK OK" at the end, or stops at the first failure.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
case "$(uname -s)" in
    Darwin) plat=darwin-$(uname -m) ;;
    *) plat=linux-$(uname -m) ;;
esac
# the stock Quake Live install (read only), for build_stadium.sh and smoke.sh
if [ -z "$QL_BASEPATH" ]; then
    case "$(uname -s)" in
        Darwin) QL_BASEPATH="$HOME/Library/Application Support/ioquakelive" ;;
        *) QL_BASEPATH="$HOME/.steam/steam/steamapps/common/Quake Live" ;;
    esac
fi
export QL_BASEPATH
log=${CHECK_LOG_DIR:-$root/build}/olympics-check
mkdir -p "$log"

echo "== game modules"
make release BUILD_CLIENT=0 BUILD_SERVER=0 BUILD_GAME_QVM=0 -j4 > "$log/make.log" 2>&1 ||
    { tail -30 "$log/make.log"; echo "FAIL: game build, see $log/make.log"; exit 1; }
grep -E "g_((gametype_)?olympics|oly)[a-z_]*\.[ch].*warning" "$log/make.log" &&
    { echo "FAIL: warnings in olympics code"; exit 1; }
# O-10, O-11, O-14: a dedicated server echoes every broadcast print to its
# console, so Olympics chat goes to each client (OLY_ChatLines) next to a log
# line. The smoke test catches the messages bots can make; this catches the
# rest (a new record, who is out, a heat run again).
grep -n -E 'PrintMsg\(NULL|SendServerCommand\(-1, *(va\()?"print' code/game/g_gametype_olympics.c \
    code/game/g_olympics_*.c code/game/g_oly_*.c && { echo "FAIL: a broadcast print in olympics code (use OLY_ChatLines)"; exit 1; }

echo "== records regression"
b=build/release-$plat/baseq3
for flags in "" "-DNDEBUG"; do
    cc -DQAGAME $flags tests/olympics_records_regression.c "$b"/game/g_olympics_records.o \
        "$b"/game/g_olympics_json.o "$b"/game/g_olympics_stations.o "$b"/game/g_json.o \
        "$b"/qcommon/q_math.o "$b"/qcommon/q_shared.o -lm -o build/olympics-records-test
    build/olympics-records-test > "$log/records$flags.log" 2>&1 ||
        { tail -20 "$log/records$flags.log"; echo "FAIL: records regression $flags"; exit 1; }
done

echo "== chat commands regression"
# O-50: the "!h"/"!vote" parser against hostile chat (format specifiers,
# colour codes, separators, newlines, UTF-8, huge numbers, names), and a fuzz
for flags in "" "-DNDEBUG"; do
    cc -DQAGAME $flags tests/olympics_chat_regression.c "$b"/game/g_olympics_chatparse.o \
        "$b"/qcommon/q_math.o "$b"/qcommon/q_shared.o -lm -o build/olympics-chat-test
    build/olympics-chat-test > "$log/chat$flags.log" 2>&1 ||
        { tail -20 "$log/chat$flags.log"; echo "FAIL: chat commands regression $flags"; exit 1; }
done
grep '^fuzz: ' "$log/chat.log" | sed 's/^/  /'
# O-50: chat text never reaches a format string, a command buffer or the log:
# only the parser reads it, and the chat module has no console command at all
grep -n -E 'trap_SendConsoleCommand|Cbuf_|trap_EA_Command|trap_Argv|ConcatArgs' code/game/g_olympics_chat.c \
    code/game/g_olympics_chatparse.c && { echo "FAIL: the chat commands run or read commands (O-50)"; exit 1; }
grep -q 'Say ^3!h^7 in chat for help' code/game/g_gametype_olympics.c ||
    { echo "FAIL: the Olympics welcome no longer says !h shows the help (O-50)"; exit 1; }
grep -q 'OLY_ChatCommand(ent, p)' code/game/g_cmds.c ||
    { echo "FAIL: Cmd_Say_f no longer hands chat to OLY_ChatCommand (O-50)"; exit 1; }
echo "== ghost regression"
# O-52: the ghost file encoded and decoded, and broken files refused (fuzzed)
cc -DQAGAME tests/olympics_ghost_regression.c "$b"/game/g_olympics_ghostfile.o "$b"/qcommon/q_math.o \
    "$b"/qcommon/q_shared.o -lm -o build/olympics-ghost-test > "$log/ghost-build.log" 2>&1 ||
    { tail -20 "$log/ghost-build.log"; echo "FAIL: ghost regression build"; exit 1; }
build/olympics-ghost-test > "$log/ghost.log" 2>&1 ||
    { tail -20 "$log/ghost.log"; echo "FAIL: ghost regression"; exit 1; }
grep "^ghost: the longest run" "$log/ghost.log" | sed 's/^ghost: /  /'

echo "== hud regression"
cc tests/olympics_hud_regression.c "$b"/qcommon/q_shared.o "$b"/qcommon/q_math.o -Icode/qcommon -lm \
    -o build/olympics-hud-test
build/olympics-hud-test > "$log/hud.log" 2>&1 ||
    { tail -20 "$log/hud.log"; echo "FAIL: hud regression"; exit 1; }

echo "== fixed-step physics regression"
# O-53: the same input moves the same at 60, 125, 250 and 333 fps
cc -DQAGAME -O2 -Icode/game tests/olympics_fixedstep_regression.c code/game/bg_pmove.c code/game/bg_slidemove.c \
    code/game/bg_misc.c code/qcommon/q_math.c code/qcommon/q_shared.c -lm -o build/olympics-fixedstep-test \
    > "$log/fixedstep-build.log" 2>&1 ||
    { tail -20 "$log/fixedstep-build.log"; echo "FAIL: fixed-step regression build"; exit 1; }
build/olympics-fixedstep-test > "$log/fixedstep.log" 2>&1 ||
    { tail -30 "$log/fixedstep.log"; echo "FAIL: fixed-step regression"; exit 1; }
grep -E "^(vq3|cpm) +(strafe|longjump) " "$log/fixedstep.log" | sed 's/^/  /'

echo "== fair play regression"
# O-53: run logs (and malformed ones), flag thresholds, oly_review's arguments;
# with the address and undefined sanitizers where the compiler has them
fair_src="tests/olympics_fair_regression.c code/game/g_olympics_runlog.c code/qcommon/q_shared.c code/qcommon/q_math.c"
# shellcheck disable=SC2086
cc -DQAGAME -g -fsanitize=address,undefined $fair_src -lm -o build/olympics-fair-test > "$log/fair-build.log" 2>&1 ||
    cc -DQAGAME -g $fair_src -lm -o build/olympics-fair-test > "$log/fair-build.log" 2>&1 ||
    { tail -20 "$log/fair-build.log"; echo "FAIL: fair play regression build"; exit 1; }
build/olympics-fair-test > "$log/fair.log" 2>&1 ||
    { tail -20 "$log/fair.log"; echo "FAIL: fair play regression"; exit 1; }
grep -E "^fuzz:" "$log/fair.log" | sed 's/^/  /'

echo "== announcer clips"
# O-48: every phrase the game sends, and every event's title, has an English clip
python3 misc/olympics/announcer/gen_announcer.py --check > "$log/announcer.log" 2>&1 ||
    { cat "$log/announcer.log"; echo "FAIL: announcer clips (misc/olympics/announcer/gen_announcer.py)"; exit 1; }
tail -1 "$log/announcer.log" | sed 's/^announcer: /  /'

echo "== client guid regression"
cc tests/client_guid_regression.c code/qcommon/md5.c code/qcommon/q_shared.c code/qcommon/q_math.c -lm \
    -o build/client-guid-test > "$log/guid-build.log" 2>&1 ||
    { tail -20 "$log/guid-build.log"; echo "FAIL: client guid regression build"; exit 1; }
build/client-guid-test > "$log/guid.log" 2>&1 ||
    { tail -20 "$log/guid.log"; echo "FAIL: client guid regression"; exit 1; }

echo "== renderer overbright regression"
cc tests/renderer_overbright_regression.c -Icode/qcommon -o build/renderer-overbright-test \
    > "$log/overbright-build.log" 2>&1 ||
    { tail -20 "$log/overbright-build.log"; echo "FAIL: renderer overbright regression build"; exit 1; }
build/renderer-overbright-test > "$log/overbright.log" 2>&1 ||
    { tail -20 "$log/overbright.log"; echo "FAIL: renderer overbright regression"; exit 1; }
# R-02: the test above models the skybox colour; this ties it to the code
awk '/^static void DrawSkySide/,/^}/' code/renderergl2/tr_sky.c | grep -q 'color\[2\] = tr.identityLight;' ||
    { echo "FAIL: opengl2 DrawSkySide no longer draws the skybox at tr.identityLight (R-02)"; exit 1; }

echo "== renderer dst alpha regression"
cc tests/renderer_dstalpha_regression.c -Icode/qcommon -o build/renderer-dstalpha-test \
    > "$log/dstalpha-build.log" 2>&1 ||
    { tail -20 "$log/dstalpha-build.log"; echo "FAIL: renderer dst alpha regression build"; exit 1; }
build/renderer-dstalpha-test > "$log/dstalpha.log" 2>&1 ||
    { tail -20 "$log/dstalpha.log"; echo "FAIL: renderer dst alpha regression"; exit 1; }
# R-03: the test above models the parse; this ties it to the code
[ "$(grep -c 'name = R_OpaqueTargetBlendName( name );' code/renderergl1/tr_shader.c)" = 2 ] ||
    { echo "FAIL: opengl1 NameTo*BlendMode no longer parse dst alpha as a window does (R-03)"; exit 1; }
grep -q 'Cvar_Get("r_ignoreDstAlpha", "1"' code/renderergl2/tr_init.c ||
    { echo "FAIL: opengl2 r_ignoreDstAlpha no longer defaults to 1 (R-03)"; exit 1; }

echo "== renderer ssgi regression"
cc tests/renderer_ssgi_regression.c -lm -o build/renderer-ssgi-test > "$log/ssgi-build.log" 2>&1 ||
    { tail -20 "$log/ssgi-build.log"; echo "FAIL: renderer ssgi regression build"; exit 1; }
build/renderer-ssgi-test > "$log/ssgi.log" 2>&1 ||
    { tail -20 "$log/ssgi.log"; echo "FAIL: renderer ssgi regression"; exit 1; }
# R-04: the test above models the shaders; this ties it to them
grep -q 'gl_FragColor.rgb = sqrt(max(gl_FragColor.rgb, vec3(0.0)));' code/renderergl2/glsl/lightall_fp.glsl ||
    { echo "FAIL: lightall's PBR path takes the root of values below zero again (R-04)"; exit 1; }
awk '/^#if defined\(PASS_HOT\)$/,/^#endif$/' code/renderergl2/glsl/ssgi_fp.glsl | grep -q 'isnan(frame)' ||
    { echo "FAIL: ssgi PASS_HOT no longer drops non-finite texels of the frame (R-04)"; exit 1; }
awk '/^#if defined\(PASS_HOT\)$/,/^#endif$/' code/renderergl2/glsl/ssgi_fp.glsl | grep -q 'NearWhite(dot(own,' ||
    { echo "FAIL: ssgi judges near white with last frame's bounce in it again (R-04)"; exit 1; }
if grep -q 'FBO_FastBlit(fbo, box, &ssgi.light.fbo' code/renderergl2/tr_ssgi.c; then
    echo "FAIL: ssgi blits the raw frame into its low resolution copy again (R-04)"; exit 1
fi

echo "== flood and respawn regression"
cc tests/flood_respawn_regression.c -o build/flood-respawn-test > "$log/flood-build.log" 2>&1 ||
    { tail -20 "$log/flood-build.log"; echo "FAIL: flood/respawn regression build"; exit 1; }
build/flood-respawn-test > "$log/flood.log" 2>&1 ||
    { tail -20 "$log/flood.log"; echo "FAIL: flood/respawn regression"; exit 1; }
# R-05: the test above runs the helpers; this ties them to their callers
grep -q 'SV_FloodScore(cl->floodScore' code/server/sv_client.c ||
    { echo "FAIL: sv_client.c no longer scores floods with SV_FloodScore (R-05)"; exit 1; }
grep -q 'CG_NewSpawnCount(ps->persistant\[PERS_SPAWN_COUNT\]' code/cgame/cg_playerstate.c ||
    { echo "FAIL: the cgame respawns on any spawn count change again (R-05)"; exit 1; }

if [ -z "$SKIP_MAP" ]; then
    echo "== stadium map"
    misc/olympics/stadium/build_stadium.sh "$root/build/olympics-map" > "$log/map.log" 2>&1 ||
        { tail -20 "$log/map.log"; echo "FAIL: stadium map"; exit 1; }
    sed -n 's/^using /  /p; /^[a-z]*: [0-9]* s$/s/^/  /p; /^warning:/p' "$log/map.log"
    # O-18, O-19: the flags' opaque shaders, by the names the cgame asks for
    for def in OLY_FLAG_SHADER OLY_FLAG_WHITE_SHADER; do
        flagshader=$(sed -n "s/^#define $def \"\\(.*\\)\"\$/\\1/p" code/game/bg_public.h)
        [ -n "$flagshader" ] && unzip -p "$root/build/olympics-map/oly_stadium.pk3" scripts/oly_stadium.shader |
            grep -q -x "$flagshader" ||
            { echo "FAIL: the stadium pk3 has no shader \"$flagshader\" ($def, gen_stadium.py SHADERS)"; exit 1; }
        echo "  flag shader: $flagshader"
    done
    # O-20: every textures/oly image the shaders use ships in the pk3, and the
    # flag bodies are not drawn with rgbGen const, which overbright doubles
    shaders=$(unzip -p "$root/build/olympics-map/oly_stadium.pk3" scripts/oly_stadium.shader)
    for img in $(printf '%s\n' "$shaders" | sed -n 's/^[[:space:]]*map \(textures\/oly\/[^[:space:]]*\)/\1/p' | sort -u); do
        unzip -l "$root/build/olympics-map/oly_stadium.pk3" "$img" > /dev/null ||
            { echo "FAIL: the stadium pk3 has no $img (venues/shaders.py IMAGES, build_stadium.sh)"; exit 1; }
    done
    # O-24: every station with a run-up says how far its start area reaches
    # back (a wall stands there in the map)
    unzip -p "$root/build/olympics-map/oly_stadium.pk3" olympics/maps/oly_stadium.json | python3 -c '
import json, sys
st = json.load(sys.stdin)["stations"]
bad = [e for e in ("longjump", "padjump", "strafejump", "timetrial", "hurdles") if not st.get(e, {}).get("back")]
print("  start areas: " + " ".join("%s %d m" % (e, st[e]["back"] // 32) for e in st if st[e].get("back")))
sys.exit(1 if bad else 0)' || { echo "FAIL: a station with a run-up has no \"back\" (gen_stadium.py, O-24)"; exit 1; }
    # O-48: the announcer's clips ship in the pk3
    unzip -Z1 "$root/build/olympics-map/oly_stadium.pk3" | grep -q -x "sound/oly/announcer/en/go.wav" ||
        { echo "FAIL: the stadium pk3 has no announcer clips (build_stadium.sh, misc/olympics/announcer)"; exit 1; }
    echo "  announcer clips: $(unzip -Z1 "$root/build/olympics-map/oly_stadium.pk3" | grep -c '^sound/oly/announcer/.*\.wav$')"
    printf '%s\n' "$shaders" | awk '/^textures\/oly\/flag_/{f=1} f&&/rgbGen const/{bad=1} /^}/{f=0} END{exit bad}' ||
        { echo "FAIL: a flag shader uses rgbGen const, which r_overBrightBits doubles (O-20)"; exit 1; }
    # R-06: under the competitive preset (r_vertexLight 1, r_picmip 10) a
    # lightmapped surface keeps only its image times the light, and an image
    # without nopicmip shrinks to one pixel: each lit textures/oly shader takes
    # its colour from an image of our own (no rgbGen const), with nopicmip,
    # and the flags keep their stages (novlcollapse)
    printf '%s\n' "$shaders" | awk '
        /^textures\/oly\//{name=$1; lm=0; konst=0; nopic=0; novl=0}
        /map \$lightmap/{lm=1} /rgbGen const/{konst=1} /^[[:space:]]*nopicmip/{nopic=1} /^[[:space:]]*novlcollapse/{novl=1}
        /^}/{ if (name != "" && lm && (konst || !nopic)) { print "  " name; bad=1 }
              if (name ~ /^textures\/oly\/flag_/ && !novl) { print "  " name " (novlcollapse)"; bad=1 }
              name="" }
        END{exit bad}' ||
        { echo "FAIL: a lit stadium shader is tinted with rgbGen const or lacks nopicmip (R-06, venues/shaders.py)"; exit 1; }
fi
if [ -z "$SKIP_SMOKE" ]; then
    echo "== engine"
    make release BUILD_CLIENT=1 BUILD_GAME_QVM=0 BUILD_RENDERER_OPENGL1=0 BUILD_RENDERER_OPENGL2=0 \
        BUILD_RENDERER_VULKAN=0 -j4 > "$log/make-engine.log" 2>&1 ||
        { tail -30 "$log/make-engine.log"; echo "FAIL: engine build, see $log/make-engine.log"; exit 1; }
    echo "== dedicated server stops on SIGTERM and SIGINT"
    # O-27: like quit, with no "SIGNAL FAULT" and no hang
    SIGTERM_LOG="$log/sigterm" misc/olympics/sigterm.sh > "$log/sigterm.out" 2>&1 ||
        { cat "$log/sigterm.out"; echo "FAIL: dedicated server shutdown on a signal, see $log/sigterm-*.log"; exit 1; }
    tail -1 "$log/sigterm.out"
    pk3=$root/build/olympics-map/oly_stadium.pk3
    # bots walk the map when it has an .aas (O-14); SMOKE_BOT=0 turns them off
    if [ "$SMOKE_BOT" = 0 ]; then
        bot=; echo "  bots: off (SMOKE_BOT=0)"
    elif [ -n "$SMOKE_BOT" ]; then
        bot=1; echo "  bots: on (SMOKE_BOT=$SMOKE_BOT)"
    elif unzip -Z1 "$pk3" 2> /dev/null | grep -q -x "maps/oly_stadium.aas"; then
        bot=1; echo "  bots: on (the pk3 has maps/oly_stadium.aas)"
    else
        bot=; echo "  bots: off (no maps/oly_stadium.aas in the pk3; build_stadium.sh needs mbspc)"
    fi
    echo "== smoke"
    # O-51: the VQ3 run (below) goes alongside this one: with a pilot in
    # every event each takes about 13 minutes, and the two do not share files
    SMOKE_PHYSICS=vq3 SMOKE_BOT=$bot SMOKE_LOG="$log/smoke-vq3.log" misc/olympics/smoke.sh "$pk3" \
        > "$log/smoke-vq3.out" 2>&1 &
    vq3pid=$!
    SMOKE_BOT=$bot SMOKE_LOG="$log/smoke.log" misc/olympics/smoke.sh "$pk3" > "$log/smoke.out" 2>&1 ||
        { cat "$log/smoke.out"; wait $vq3pid || true; echo "FAIL: smoke test, see $log/smoke.log"; exit 1; }
    grep -E "^  (bots|physics):" "$log/smoke.out" || true
    tail -1 "$log/smoke.out"
    # O-28: every event explains itself (brief, rules, howto within the chat
    # lines), and every event that needs a station has one in the stadium's
    # station file. The game checks its event tables at map start; smoke.sh
    # fails on its "bad event" and "has no station" lines.
    events=$(grep -E "^olympics: [0-9]+ events checked, " "$log/smoke.log" | tail -1)
    echo "$events" | grep -q -E "^olympics: [0-9]+ events checked, 0 with bad texts, 0 without a station here\$" ||
        { echo "FAIL: the event tables: ${events:-no \"events checked\" line} (see $log/smoke.log)"; exit 1; }
    echo "  $(echo "$events" | sed 's/^olympics: //')"
    echo "== smoke with VQ3 physics"
    # O-26: the same run on a VQ3 server (the one above runs the default, CPM);
    # started with it (O-51)
    wait $vq3pid ||
        { cat "$log/smoke-vq3.out"; echo "FAIL: smoke test with VQ3 physics, see $log/smoke-vq3.log"; exit 1; }
    grep -E "^  (bots|physics):" "$log/smoke-vq3.out" || true
    tail -1 "$log/smoke-vq3.out"
    echo "== smoke without stations"
    # the same map with its station file taken out: the mode must say so
    nost=$root/build/olympics-map/nostations
    mkdir -p "$nost"
    rm -f "$nost/oly_stadium.pk3"
    cp "$root/build/olympics-map/oly_stadium.pk3" "$nost/oly_stadium.pk3"
    zip -q -d "$nost/oly_stadium.pk3" olympics/maps/oly_stadium.json
    SMOKE_STATIONS=0 SMOKE_BOT=$bot SMOKE_LOG="$log/smoke-nostations.log" misc/olympics/smoke.sh "$nost/oly_stadium.pk3" \
        > "$log/smoke-nostations.out" 2>&1 ||
        { cat "$log/smoke-nostations.out"; echo "FAIL: smoke test without stations, see $log/smoke-nostations.log"; exit 1; }
    grep "^  bots:" "$log/smoke-nostations.out" || true
    tail -1 "$log/smoke-nostations.out"
    echo "== smoke can fail"
    # a planted unknown event: the smoke test must catch it in the console
    SMOKE_EXPECT_FAIL="usage: oly_event" SMOKE_LOG="$log/smoke-expect-fail.log" \
        misc/olympics/smoke.sh "$root/build/olympics-map/oly_stadium.pk3" > "$log/smoke-expect-fail.out" 2>&1 ||
        { cat "$log/smoke-expect-fail.out"; echo "FAIL: the smoke test did not fail as expected, see $log/smoke-expect-fail.log"; exit 1; }
    tail -1 "$log/smoke-expect-fail.out"
    echo "== smoke with the Steam config"
    # O-17: the real Steam Quake Live configs apply (server.cfg, autoexec.cfg,
    # mappool, ...), read only; the homepath stays temporary. The Steam path is
    # the one the engine finds (Sys_SteamPath).
    steampath=
    case "$(uname -s)" in
        Darwin) places="/Library/Application Support/Steam/steamapps/common/Quake Live" ;;
        *) places="/.steam/steam/steamapps/common/Quake Live
/.local/share/Steam/steamapps/common/Quake Live
/.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/common/Quake Live" ;;
    esac
    steampath=$(echo "$places" | while IFS= read -r p; do
        [ -d "$HOME$p" ] && { echo "$HOME$p"; break; }; done)
    if [ -z "$steampath" ]; then
        echo "  skip: no Steam Quake Live path found (the engine looks in \$HOME$(echo "$places" | head -1))"
    else
        SMOKE_STEAM=1 SMOKE_BOT=$bot SMOKE_LOG="$log/smoke-steam.log" misc/olympics/smoke.sh "$pk3" \
            > "$log/smoke-steam.out" 2>&1 ||
            { cat "$log/smoke-steam.out"
              echo "FAIL: the real Steam Quake Live config ($steampath, $QL_BASEPATH) breaks Olympics, see $log/smoke-steam.log"
              exit 1; }
        grep -E "^  (steam|bots):" "$log/smoke-steam.out" || true
        tail -1 "$log/smoke-steam.out"
    fi
    echo "== smoke with a bad Steam config can fail"
    # a planted Steam path whose server.cfg leaves one player slot (the command
    # line does not set it): the Steam step must catch it
    bad=$root/build/olympics-map/badsteam
    mkdir -p "$bad/baseq3"
    echo 'seta sv_maxclients 1' > "$bad/baseq3/server.cfg"
    SMOKE_STEAM=1 SMOKE_STEAMPATH="$bad" \
        SMOKE_EXPECT_FAIL="sv_maxclients \"1\"" SMOKE_LOG="$log/smoke-steam-bad.log" \
        misc/olympics/smoke.sh "$pk3" > "$log/smoke-steam-bad.out" 2>&1 ||
        { cat "$log/smoke-steam-bad.out"; echo "FAIL: the Steam step did not fail on a bad config, see $log/smoke-steam-bad.log"; exit 1; }
    tail -1 "$log/smoke-steam-bad.out"
fi
echo "OLYMPICS CHECK OK"
