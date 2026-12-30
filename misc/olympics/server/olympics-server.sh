#!/bin/sh
# OpenQL Olympics dedicated server (no window): oly_stadium in race with oly_enable 1.
# Lives next to current/ in the install (on Titan: ~/Games/openql-olympics/). The copy
# in the repo is misc/olympics/server/; docs in docs/olympics/SERVER.md.
#
#   ./olympics-server.sh            LAN server (dedicated 1, sv_master 0), in the foreground (Ctrl+C stops it)
#   ./olympics-server.sh internet   internet server (dedicated 2, sv_master 1: listed on the Steam master)
#
# The Steam master listing depends only on sv_master (default 1), not on dedicated:
# the engine sends Steam heartbeats when sv_master is not 0. So lan mode sets
# sv_master 0 (local only, not in the public list) and internet mode sets it to 1.
#   ./olympics-server.sh stop       stops a server started with OLY_BACKGROUND=1
#   ./olympics-server.sh status     says whether that server is running
#
# Environment:
#   OLY_BOTS=N        add N bots at start (addbot; up to 8). They run the events they
#                     know (oly_botPilot) but never set records. Default 0: no bots.
#                     (bot_minplayers does not work in race, so they stay when humans join;
#                     remove one from the console/rcon with: kick <name>)
#   OLY_BOT_SKILL=3   bot skill, 1-5.
#   OLY_PHYSICS=cpm   movement physics, vq3 or cpm (default cpm; +set oly_physics).
#                     Records are kept apart per physics.
#   OLY_RCON=secret   rcon password (passed on the command line, never written to a file).
#                     Default: none, rcon off.
#   OLY_PORT=27960    UDP port.
#   OLY_HOME=dir      server home (default ./server-home). Records go to
#                     $OLY_HOME/baseq3/olympics/, logs to $OLY_HOME/baseq3/qconsole.log
#                     and $OLY_HOME/baseq3/olympics-games.log.
#   OLY_BACKGROUND=1  run detached; pid in $OLY_HOME/olympics-server.pid, console
#                     output in $OLY_HOME/olympics-server.out.
#
# Console commands for a running server (either mode) go through a fifo:
#   printf 'oly_top\n' > server-home/baseq3/olympics-server.pipe
# "stop" sends "quit" there: a clean shutdown. Since fork-build 7ea243c4 (O-27) SIGTERM and
# SIGINT also quit cleanly, so "stop" falls back to SIGTERM if the fifo does not answer.
#
# Settings live in olympics-server.cfg next to this script (copied into the home
# on every start, then exec'd after the engine's server.cfg, so its values win).
# Extra arguments after the mode go to the engine, e.g. ./olympics-server.sh lan +set oly_roundTime 90
ROOT=$(cd "$(dirname "$0")" && pwd)
HOME_DIR=${OLY_HOME:-$ROOT/server-home}
PIDFILE=$HOME_DIR/olympics-server.pid
PIPE=$HOME_DIR/baseq3/olympics-server.pipe
PORT=${OLY_PORT:-27960}
BOTS=${OLY_BOTS:-0}
BOT_SKILL=${OLY_BOT_SKILL:-3}
PHYSICS=${OLY_PHYSICS:-cpm}

running_pid() {
    [ -f "$PIDFILE" ] || return 1
    pid=$(cat "$PIDFILE")
    # only our own server: the pid must still be an openql dedicated process
    if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null &&
        tr '\0' ' ' < "/proc/$pid/cmdline" 2>/dev/null | grep -q 'openql.*dedicated'; then
        echo "$pid"
        return 0
    fi
    return 1
}

mode=${1:-lan}
case "$PHYSICS" in vq3|cpm) ;; *) echo "OLY_PHYSICS must be vq3 or cpm" >&2; exit 2 ;; esac
case "$mode" in
    stop)
        if pid=$(running_pid); then
            # a write to the fifo blocks if nobody reads it: give it 3 s;
            # if that fails, or the server does not quit, fall back to SIGTERM
            if timeout 3 sh -c 'printf "quit\n" > "$1"' sh "$PIPE"; then
                for _ in 1 2 3 4 5 6 7 8 9 10; do
                    kill -0 "$pid" 2>/dev/null || break
                    sleep 0.5
                done
            else
                echo "could not send quit through $PIPE"
            fi
            if kill -0 "$pid" 2>/dev/null; then
                echo "sending SIGTERM to $pid"
                kill -TERM "$pid" 2>/dev/null
                for _ in 1 2 3 4 5 6 7 8 9 10; do
                    kill -0 "$pid" 2>/dev/null || break
                    sleep 0.5
                done
            fi
            if kill -0 "$pid" 2>/dev/null; then
                echo "server $pid did not quit; if it hangs: kill -9 $pid"
                exit 1
            fi
            rm -f "$PIDFILE"
            echo "server $pid stopped"
        else
            echo "no server running from $PIDFILE"
        fi
        exit 0 ;;
    status)
        if pid=$(running_pid); then echo "running, pid $pid, port $PORT"; else echo "not running"; fi
        exit 0 ;;
    lan) DEDICATED=1; MASTER=0; [ $# -gt 0 ] && shift ;;
    internet) DEDICATED=2; MASTER=1; shift ;;
    +*|-*) DEDICATED=1; MASTER=0 ;;
    *) echo "usage: $0 [lan|internet|stop|status] [+engine args...]" >&2; exit 2 ;;
esac
if pid=$(running_pid); then
    echo "a server is already running (pid $pid); stop it first: $0 stop" >&2
    exit 1
fi

mkdir -p "$HOME_DIR/baseq3"
cp "$ROOT/olympics-server.cfg" "$HOME_DIR/baseq3/olympics-server.cfg"
# The map is the one the local client uses: link it, never copy (one pk3 to update).
ln -sfn "$ROOT/home/baseq3/oly_stadium.pk3" "$HOME_DIR/baseq3/oly_stadium.pk3"

set -- +set dedicated "$DEDICATED" +set sv_master "$MASTER" +set net_port "$PORT" +set fs_homepath "$HOME_DIR" \
    +set com_pipefile olympics-server.pipe +set oly_physics "$PHYSICS" \
    +exec olympics-server.cfg "$@"
[ -n "$OLY_RCON" ] && set -- "$@" +set rcon_password "$OLY_RCON"
set -- "$@" +map oly_stadium race
n=0
for bot in Sarge Grunt Major Visor Slash Anarki Keel Bitterman; do
    [ "$n" -ge "$BOTS" ] && break
    set -- "$@" +addbot "$bot" "$BOT_SKILL"
    n=$((n + 1))
done

# The engine takes iobin.pk3 and the game modules from its own folder (fs_basepath
# defaults to the working dir), and Quake Live's pak00.pk3 from the Steam install.
cd "$ROOT/current" || exit 1
if [ "$OLY_BACKGROUND" = 1 ]; then
    nohup ./openql.x86_64 "$@" > "$HOME_DIR/olympics-server.out" 2>&1 < /dev/null &
    echo $! > "$PIDFILE"
    echo "server started, pid $!, port $PORT (dedicated $DEDICATED, physics $PHYSICS); log $HOME_DIR/baseq3/qconsole.log"
    echo "stop it with: $0 stop"
else
    exec ./openql.x86_64 "$@"
fi
