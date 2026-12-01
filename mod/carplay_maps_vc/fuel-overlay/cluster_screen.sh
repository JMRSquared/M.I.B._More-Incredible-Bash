#!/bin/ksh
# Owns the cockpit map window and shows one of three screens on it:
#
#   dash     the vehicle screen (vehlog-dash)
#   native   the car's own map (no player runs; the cockpit shows its map)
#   carplay  the CarPlay picture (stream-player), only while CarPlay streams
#
# The screen is named in /tmp/clustermap_mode. VEHLOG.jar changes it on a long
# press of the steering wheel OK button: dash -> native -> carplay -> dash
# (carplay is skipped while CarPlay is not connected). When CarPlay connects,
# the screen switches to it; when it disconnects, back to the vehicle screen.
#
# Started once per boot from lsd.sh (line marked #MIB_CLUSTER_SCREEN).
# carplay_cluster.sh writes the CarPlay dio_manager pid to
# /tmp/clustermap_carplay_owner while it lives.
PATH=/proc/boot:/bin:/usr/bin:/usr/sbin:/sbin:/eso/bin:/mnt/app/eso/bin:/mnt/app/navigation:/mnt/app/armle/bin:/mnt/app/armle/usr/bin
export PATH

DASH=/mnt/app/navigation/vehlog-dash
PLAYER=/mnt/app/navigation/stream-player
SOURCE=tcp://127.0.0.1:19820
STATE=/tmp/mibr-carplay111.state
OWNER_FILE=/tmp/clustermap_carplay_owner
MODE_FILE=/tmp/clustermap_mode
UP_FILE=/tmp/clustermap_carplay_up
CONF=/mnt/persist/fueloverlay.conf
PIDFILE=/tmp/cluster_screen.pid
DASH_LOG=/tmp/vehlog-dash.log
PLAYER_LOG=/tmp/stream-player-carplay.log
START_DELAY=${CLUSTER_SCREEN_DELAY:-25}

log() { echo "cluster_screen `date +%H:%M:%S 2>/dev/null` $*"; }

# One supervisor per boot: lsd.sh runs again when the HMI restarts.
if [ -r "$PIDFILE" ]; then
    OLD=`cat "$PIDFILE" 2>/dev/null`
    if [ -n "$OLD" ] && [ "$OLD" != $$ ] && kill -0 "$OLD" 2>/dev/null; then
        log "already running as $OLD"
        exit 0
    fi
fi
echo $$ > "$PIDFILE"

conf_value() {
    [ -r "$CONF" ] && sed -n "s/^[ 	]*$1=\([a-z]*\).*/\1/p" "$CONF" 2>/dev/null | tail -1
}

START_MODE=`conf_value screen_at_start`
case "$START_MODE" in dash|native) ;; *) START_MODE=dash ;; esac

set_mode() {
    echo "$1" > "$MODE_FILE.sh-tmp" && mv "$MODE_FILE.sh-tmp" "$MODE_FILE"
    log "screen -> $1 ($2)"
}

read_mode() {
    m=`cat "$MODE_FILE" 2>/dev/null`
    case "$m" in dash|native|carplay) echo "$m" ;; *) echo "$START_MODE" ;; esac
}

carplay_up() {
    o=`cat "$OWNER_FILE" 2>/dev/null`
    [ -n "$o" ] && kill -0 "$o" 2>/dev/null && [ "`cat "$STATE" 2>/dev/null`" = streaming ]
}

DASH_PID=
DASH_START=0
DASH_FAILS=0
CP_PID=
CP_START=0
CP_FAILS=0

running() { [ -n "$1" ] && kill -0 "$1" 2>/dev/null; }

stop_pid() {
    pid=$1
    running "$pid" || return
    log "stopping $2 ($pid)"
    kill -TERM "$pid" 2>/dev/null
    n=0
    # Each player puts the stock map back before it exits; allow it the time.
    while running "$pid" && [ $n -lt 8 ]; do sleep 1; n=`expr $n + 1`; done
    running "$pid" && kill -9 "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
}

stop_dash() { stop_pid "$DASH_PID" vehlog-dash; DASH_PID=; }
stop_carplay() { stop_pid "$CP_PID" stream-player; CP_PID=; }

now_s() { echo ${SECONDS%%.*}; }

# A program that keeps dying within 30 s is given up on after 5 tries,
# and the car's own map is shown instead.
ensure_dash() {
    running "$DASH_PID" && return
    if [ -n "$DASH_PID" ]; then
        wait "$DASH_PID" 2>/dev/null
        [ `expr \`now_s\` - $DASH_START` -ge 30 ] && DASH_FAILS=0
        DASH_FAILS=`expr $DASH_FAILS + 1`
        DASH_PID=
        if [ $DASH_FAILS -ge 5 ]; then
            DASH_FAILS=0
            set_mode native "vehlog-dash failed 5 times"
            return
        fi
        sleep 2
    fi
    [ -x "$DASH" ] || { set_mode native "no $DASH"; return; }
    echo "==== vehlog-dash ====" >> "$DASH_LOG"
    "$DASH" >> "$DASH_LOG" 2>&1 &
    DASH_PID=$!
    DASH_START=`now_s`
    log "vehlog-dash started ($DASH_PID)"
}

ensure_carplay() {
    running "$CP_PID" && return
    if [ -n "$CP_PID" ]; then
        wait "$CP_PID" 2>/dev/null
        [ `expr \`now_s\` - $CP_START` -ge 30 ] && CP_FAILS=0
        CP_FAILS=`expr $CP_FAILS + 1`
        CP_PID=
        if [ $CP_FAILS -ge 5 ]; then
            CP_FAILS=0
            set_mode dash "stream-player failed 5 times"
            return
        fi
        sleep 2
    fi
    echo "==== stream-player for CarPlay ====" >> "$PLAYER_LOG"
    "$PLAYER" --no-ack "$SOURCE" >> "$PLAYER_LOG" 2>&1 &
    CP_PID=$!
    CP_START=`now_s`
    log "stream-player started ($CP_PID)"
}

cleanup() {
    stop_dash
    stop_carplay
    rm -f "$UP_FILE"
    [ "`cat $PIDFILE 2>/dev/null`" = $$ ] && rm -f "$PIDFILE"
}
trap cleanup 0
trap 'exit 0' 1 2 15

log "started; waiting ${START_DELAY}s for the cockpit, first screen: $START_MODE"
sleep "$START_DELAY"
[ -r "$MODE_FILE" ] || set_mode "$START_MODE" "boot"

WAS_UP=0
while :; do
    if carplay_up; then
        [ -f "$UP_FILE" ] || : > "$UP_FILE"
        if [ $WAS_UP -eq 0 ]; then
            WAS_UP=1
            set_mode carplay "CarPlay connected"
        fi
    else
        rm -f "$UP_FILE"
        if [ $WAS_UP -eq 1 ]; then
            WAS_UP=0
            CP_FAILS=0
            [ "`read_mode`" = carplay ] && set_mode dash "CarPlay disconnected"
        fi
    fi

    MODE=`read_mode`
    [ "$MODE" = carplay ] && [ $WAS_UP -eq 0 ] && { set_mode dash "CarPlay not connected"; MODE=dash; }

    case "$MODE" in
        dash)
            stop_carplay
            ensure_dash
            ;;
        carplay)
            stop_dash
            ensure_carplay
            ;;
        native)
            stop_dash
            stop_carplay
            ;;
    esac
    sleep 1
done
