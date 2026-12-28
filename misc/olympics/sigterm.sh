#!/bin/sh
# O-27: a dedicated server stopped with SIGTERM or SIGINT shuts down like
# `quit`: it exits 0 within a few seconds, runs the server shutdown and
# Com_Shutdown (which removes com_pipefile), and prints no "SIGNAL FAULT".
#   misc/olympics/sigterm.sh
# Needs the engine and game modules built (make release BUILD_CLIENT=1) and the
# stock Quake Live pak in QL_BASEPATH (as smoke.sh; the map is bloodrun, from
# pak00.pk3). Everything the engine writes goes to a temporary homepath.
#   SIGTERM_LOG  console log prefix (default build/olympics-check/sigterm);
#                one log per signal, <prefix>-TERM.log and <prefix>-INT.log
# Prints "SIGTERM OK" or "SIGTERM FAIL: <reason>" and exits non zero on failure.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
case "$(uname -s)" in
    Darwin) plat=darwin-$(uname -m) ;;
    *) plat=linux-$(uname -m) ;;
esac
bin=$root/build/release-$plat/openql.$(uname -m)
iobin=$root/build/release-$plat/baseq3/iobin.pk3
if [ -z "$QL_BASEPATH" ]; then
    case "$(uname -s)" in
        Darwin) QL_BASEPATH="$HOME/Library/Application Support/ioquakelive" ;;
        *) QL_BASEPATH="$HOME/.steam/steam/steamapps/common/Quake Live" ;;
    esac
fi
logp=${SIGTERM_LOG:-$root/build/olympics-check/sigterm}

fail() { echo "SIGTERM FAIL: $*"; [ -n "$log" ] && [ -f "$log" ] && { echo "--- last lines of $log"; tail -15 "$log"; }; exit 1; }
[ -x "$bin" ] || fail "no engine at $bin (make release BUILD_CLIENT=1)"
[ -f "$iobin" ] || fail "no game modules at $iobin (make release)"
[ -f "$QL_BASEPATH/baseq3/pak00.pk3" ] || fail "no Quake Live pak at $QL_BASEPATH/baseq3/pak00.pk3 (set QL_BASEPATH)"

tmpdir=${TMPDIR:-/tmp}
tmp=$(mktemp -d "${tmpdir%/}/olympics-sigterm.XXXXXX")
case "$tmp$QL_BASEPATH" in *//*) rm -rf "$tmp"; fail "a path has \"//\": $tmp, $QL_BASEPATH" ;; esac
pid=
cleanup() {
    exec 3>&- 2> /dev/null || true
    # only the engine this script started, by its pid
    if [ -n "$pid" ]; then
        kill -9 "$pid" 2> /dev/null || true
        wait "$pid" 2> /dev/null || true
    fi
    rm -rf "$tmp"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM PIPE

mkdir -p "$tmp/base/baseq3" "$(dirname "$logp")"
for f in "$QL_BASEPATH"/baseq3/*; do
    [ -e "$f" ] || continue
    case "${f##*/}" in iobin.pk3) continue ;; esac
    ln -s "$f" "$tmp/base/baseq3/${f##*/}"
done
ln -s "$iobin" "$tmp/base/baseq3/iobin.pk3"

for sig in TERM INT; do
    log=$logp-$sig.log
    rm -rf "$tmp/home" "$tmp/in"
    mkdir -p "$tmp/home/baseq3"
    mkfifo "$tmp/in"
    # com_build 1: no Steam game server; net_enabled 0: no sockets. The
    # pipefile is made at start and removed by Com_Shutdown, so it is gone
    # only if the server shut down as `quit` does.
    "$bin" +set dedicated 1 +set com_build 1 +set net_enabled 0 +set fs_steampath "" \
        +set fs_homepath "$tmp/home" +set fs_basepath "$tmp/base" +set sv_idleExit 0 \
        +set com_pipefile sigterm.pipe +map bloodrun ffa < "$tmp/in" > "$log" 2>&1 &
    pid=$!
    exec 3> "$tmp/in"
    n=0
    until grep -q "^AAS initialized" "$log"; do
        kill -0 "$pid" 2> /dev/null || fail "engine died before the map was up"
        n=$((n + 1))
        [ $n -lt 300 ] || fail "no map after 30s"
        sleep 0.1
    done
    [ -p "$tmp/home/baseq3/sigterm.pipe" ] || fail "no com_pipefile at $tmp/home/baseq3/sigterm.pipe"
    sleep 1
    kill -"$sig" "$pid"
    n=0
    while kill -0 "$pid" 2> /dev/null && [ $n -lt 50 ]; do sleep 0.1; n=$((n + 1)); done
    kill -0 "$pid" 2> /dev/null && fail "SIG$sig: the engine did not exit within 5s (hang)"
    rc=0
    wait "$pid" || rc=$?
    pid=
    exec 3>&-
    grep -n "SIGNAL FAULT" "$log" > "$tmp/err" && fail "SIG$sig: $(head -1 "$tmp/err")"
    grep -q "^----- Server Shutdown" "$log" || fail "SIG$sig: no server shutdown in the log"
    [ -e "$tmp/home/baseq3/sigterm.pipe" ] && fail "SIG$sig: the pipefile is still there (no Com_Shutdown, not like quit)"
    [ $rc -eq 0 ] || fail "SIG$sig: exit code $rc, quit exits 0"
    echo "  SIG$sig: clean exit in $((n / 10)).$((n % 10))s"
done
log=
echo "SIGTERM OK"
