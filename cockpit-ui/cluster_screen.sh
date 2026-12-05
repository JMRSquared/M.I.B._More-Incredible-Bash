#!/bin/ksh
# Owns the cockpit map window. Its screen is one of:
#
#   native   the car's own map (no player runs; the cockpit shows its map)
#   carplay  the CarPlay picture (stream-player), only while CarPlay streams
#
# and the instrument menu (vehlog-dash) shows over either from three quick
# presses of the steering-wheel OK button until a short press of OK: VEHLOG.jar
# (ScrollPeek) writes "<events> <position> <open>" to /tmp/clustermap_peek
# and the menu shows while <open> is 1. There is no timer; the driver closes
# it. A file from an older VEHLOG.jar has no <open>: the menu then shows for
# PEEK_SECONDS after each roller event, as before. While MENU_OK exists,
# roller steps drive the open menu (the map behind does not zoom); it is
# removed whenever the menu cannot be shown.
#
# CarPlay has two sources. A wired iPhone opens CarPlay's cockpit screen
# (stream 111, the real cockpit map, port 19820, mibr-carplay111.state). A
# wireless dongle never opens it, so after MIRROR_GRACE seconds of main-screen
# video without a cockpit stream the mirror of the main screen is shown
# (port 19823, mibr-carplay110.state; libcarplay_hybrid.so serves both).
# Once a session has opened the cockpit stream it is never mirrored; the
# session ends when neither stream runs, so a dongle that connects after the
# cable is unplugged (same dio_manager) gets the mirror again.
# With the older mirror-only library the mirror itself uses port 19820.
#
# The screen is named in /tmp/clustermap_mode, which only this script writes.
# VEHLOG.jar writes a new number to /tmp/clustermap_switch when the
# steering-wheel BACK button is pressed three times quickly; this script then
# switches native <-> carplay (only while CarPlay is connected). When CarPlay connects, the screen switches to it; when it
# disconnects, back to the car's map. While CarPlay is connected the player
# runs in both screens and shows itself only in carplay (--follow-mode); only
# the instrument menu stops it, because both draw on the same cockpit layer.
#
# Started once per boot from lsd.sh (line marked #MIB_CLUSTER_SCREEN).
# carplay_cluster.sh writes the CarPlay dio_manager pid to
# /tmp/clustermap_carplay_owner while it lives.
PATH=/proc/boot:/bin:/usr/bin:/usr/sbin:/sbin:/eso/bin:/mnt/app/eso/bin:/mnt/app/navigation:/mnt/app/armle/bin:/mnt/app/armle/usr/bin
export PATH

DASH=/mnt/app/navigation/vehlog-dash
PLAYER=/mnt/app/navigation/stream-player
MAP_SOURCE=tcp://127.0.0.1:19820
MIRROR_SOURCE=tcp://127.0.0.1:19823
STATE=/tmp/mibr-carplay111.state
MIRROR_STATE=/tmp/mibr-carplay110.state
MIRROR_GRACE=${CLUSTER_SCREEN_MIRROR_GRACE:-15}
OWNER_FILE=/tmp/clustermap_carplay_owner
MODE_FILE=/tmp/clustermap_mode
UP_FILE=/tmp/clustermap_carplay_up
SWITCH_FILE=/tmp/clustermap_switch
CONF=/mnt/persist/fueloverlay.conf
PIDFILE=/tmp/cluster_screen.pid
PEEK_FILE=/tmp/clustermap_peek
MENU_OK=/tmp/clustermap_menu_ok
PEEK_SECONDS=${CLUSTER_SCREEN_PEEK_SECONDS:-5}
DASH_LOG=/tmp/vehlog-dash.log
PLAYER_LOG=/tmp/stream-player-carplay.log
START_DELAY=${CLUSTER_SCREEN_DELAY:-25}

log() { echo "cluster_screen t=${SECONDS%%.*} $*"; }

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

START_MODE=native

set_mode() {
    # Written in place: /tmp is shared memory on the unit.
    echo "$1" > "$MODE_FILE"
    log "screen -> $1 ($2)"
}

read_mode() {
    m=`cat "$MODE_FILE" 2>/dev/null`
    case "$m" in native|carplay) echo "$m" ;; *) echo "$START_MODE" ;; esac
}

# Sets CP_SOURCE to the stream the cockpit should show, or empty.
SESSION_OWNER=
SESSION_WIRED=0
MIRROR_SINCE=
pick_carplay_source() {
    CP_SOURCE=
    o=`cat "$OWNER_FILE" 2>/dev/null`
    if [ -z "$o" ] || ! kill -0 "$o" 2>/dev/null; then
        SESSION_OWNER=; SESSION_WIRED=0; MIRROR_SINCE=
        return
    fi
    if [ "$o" != "$SESSION_OWNER" ]; then
        SESSION_OWNER=$o; SESSION_WIRED=0; MIRROR_SINCE=
    fi
    MAP_ST=`cat "$STATE" 2>/dev/null`
    MIR_ST=`cat "$MIRROR_STATE" 2>/dev/null`
    if [ $SESSION_WIRED -eq 1 ] && [ "$MAP_ST" != streaming ] && [ "$MIR_ST" != streaming ]; then
        SESSION_WIRED=0; MIRROR_SINCE=
        log "CarPlay picture stopped: the next connection may be cable or dongle"
    fi
    if [ "$MAP_ST" = streaming ]; then
        if [ $SESSION_WIRED -eq 0 ] && [ -r "$MIRROR_STATE" ]; then
            log "cockpit stream opened by the iPhone: showing the CarPlay cockpit map"
        fi
        SESSION_WIRED=1
        CP_SOURCE=$MAP_SOURCE
        return
    fi
    [ $SESSION_WIRED -eq 1 ] && return
    if [ "$MIR_ST" = streaming ]; then
        [ -n "$MIRROR_SINCE" ] || MIRROR_SINCE=`now_s`
        if [ `expr \`now_s\` - $MIRROR_SINCE` -ge $MIRROR_GRACE ]; then
            CP_SOURCE=$MIRROR_SOURCE
        fi
    else
        MIRROR_SINCE=
    fi
}

DASH_PID=
DASH_START=0
DASH_FAILS=0
CP_PID=
CP_PID_SOURCE=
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
stop_carplay() { stop_pid "$CP_PID" stream-player; CP_PID=; CP_PID_SOURCE=; }

now_s() { echo ${SECONDS%%.*}; }

# A program that keeps dying within 30 s is given up on after 5 tries:
# for the vehicle screen, the menu stays off until the next boot; for CarPlay,
# the car's own map is shown instead.
PEEK_OFF=0
ensure_dash() {
    running "$DASH_PID" && return
    if [ -n "$DASH_PID" ]; then
        wait "$DASH_PID" 2>/dev/null
        [ `expr \`now_s\` - $DASH_START` -ge 30 ] && DASH_FAILS=0
        DASH_FAILS=`expr $DASH_FAILS + 1`
        DASH_PID=
        if [ $DASH_FAILS -ge 5 ]; then
            PEEK_OFF=1
            rm -f "$MENU_OK"
            log "vehlog-dash failed 5 times; instrument menu off until the next boot"
            return
        fi
    fi
    [ -x "$DASH" ] || { PEEK_OFF=1; rm -f "$MENU_OK"; log "no $DASH; instrument menu off"; return; }
    echo "==== vehlog-dash ====" >> "$DASH_LOG"
    "$DASH" >> "$DASH_LOG" 2>&1 &
    DASH_PID=$!
    DASH_START=`now_s`
    log "vehlog-dash started ($DASH_PID)"
}

ensure_carplay() {
    if running "$CP_PID" && [ "$CP_PID_SOURCE" != "$CP_SOURCE" ]; then
        stop_carplay
        CP_FAILS=0
    fi
    running "$CP_PID" && return
    if [ -n "$CP_PID" ]; then
        wait "$CP_PID" 2>/dev/null
        [ `expr \`now_s\` - $CP_START` -ge 30 ] && CP_FAILS=0
        CP_FAILS=`expr $CP_FAILS + 1`
        CP_PID=
        if [ $CP_FAILS -ge 5 ]; then
            CP_FAILS=0
            set_mode native "stream-player failed 5 times"
            return
        fi
        sleep 2
    fi
    echo "==== stream-player for CarPlay ($CP_SOURCE) ====" >> "$PLAYER_LOG"
    "$PLAYER" --no-ack --follow-mode "$CP_SOURCE" >> "$PLAYER_LOG" 2>&1 &
    CP_PID=$!
    CP_PID_SOURCE=$CP_SOURCE
    CP_START=`now_s`
    log "stream-player started ($CP_PID) on $CP_SOURCE"
}

cleanup() {
    stop_dash
    stop_carplay
    rm -f "$UP_FILE" "$MENU_OK"
    [ "`cat $PIDFILE 2>/dev/null`" = $$ ] && rm -f "$PIDFILE"
}
trap cleanup 0
trap 'exit 0' 1 2 15

log "started; waiting ${START_DELAY}s for the cockpit, first screen: $START_MODE"
sleep "$START_DELAY"
case "`cat "$MODE_FILE" 2>/dev/null`" in native|carplay) ;; *) set_mode "$START_MODE" "boot" ;; esac
# What the file says at start was written before this boot or HMI start:
# the menu opens only on a change.
PEEK_SEEN=`cat "$PEEK_FILE" 2>/dev/null`
SWITCH_SEEN=`cat "$SWITCH_FILE" 2>/dev/null`
PEEK_UNTIL=0
MENU_OPEN=0
if [ -x "$DASH" ]; then
    : > "$MENU_OK"
else
    PEEK_OFF=1
    log "no $DASH; instrument menu off"
fi

WAS_UP=0
while :; do
    pick_carplay_source
    if [ -n "$CP_SOURCE" ]; then
        [ -f "$UP_FILE" ] || : > "$UP_FILE"
        if [ $WAS_UP -eq 0 ]; then
            WAS_UP=1
            if [ "$CP_SOURCE" = "$MIRROR_SOURCE" ]; then
                set_mode carplay "CarPlay connected, no cockpit stream: main-screen mirror"
            else
                set_mode carplay "CarPlay connected"
            fi
        fi
    else
        rm -f "$UP_FILE"
        if [ $WAS_UP -eq 1 ]; then
            WAS_UP=0
            CP_FAILS=0
            [ "`read_mode`" = carplay ] && set_mode native "CarPlay disconnected"
        fi
    fi

    # BACK pressed three times: switch between the car's map and CarPlay.
    SW=`cat "$SWITCH_FILE" 2>/dev/null`
    if [ -n "$SW" ] && [ "$SW" != "$SWITCH_SEEN" ]; then
        SWITCH_SEEN=$SW
        if [ $WAS_UP -eq 0 ]; then
            log "BACK pressed 3 times: the car's map stays (CarPlay not connected)"
        elif [ "`read_mode`" = carplay ]; then
            set_mode native "BACK pressed 3 times"
        else
            set_mode carplay "BACK pressed 3 times"
        fi
    fi

    MODE=`read_mode`
    [ "$MODE" = carplay ] && [ $WAS_UP -eq 0 ] && { set_mode native "CarPlay not connected"; MODE=native; }

    # The instrument menu: open from three OK presses until OK closes it.
    P=`cat "$PEEK_FILE" 2>/dev/null`
    if [ -n "$P" ] && [ "$P" != "$PEEK_SEEN" ]; then
        PEEK_SEEN=$P
        set -- $P
        if [ $# -ge 3 ]; then
            if [ "$3" = 1 ] && [ $MENU_OPEN -eq 0 ]; then
                log "OK pressed 3 times: instrument menu open"
            elif [ "$3" != 1 ] && [ $MENU_OPEN -eq 1 ]; then
                log "OK pressed: instrument menu closed"
            fi
            [ "$3" = 1 ] && MENU_OPEN=1 || MENU_OPEN=0
            PEEK_UNTIL=0
        elif [ $PEEK_OFF -eq 0 ]; then
            [ `now_s` -lt $PEEK_UNTIL ] || log "roller turned: instrument menu open (older VEHLOG.jar, ${PEEK_SECONDS}s)"
            PEEK_UNTIL=`expr \`now_s\` + $PEEK_SECONDS`
        fi
    fi
    if [ $PEEK_OFF -eq 0 ] && { [ $MENU_OPEN -eq 1 ] || [ `now_s` -lt $PEEK_UNTIL ]; }; then
        MODE=dash
    fi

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
            # While CarPlay is connected the player keeps running behind the
            # car's map (--follow-mode reads MODE_FILE), so BACK brings it
            # back at once. A new player waits for the phone's next keyframe,
            # which can take half a minute or more.
            if [ -n "$CP_SOURCE" ]; then ensure_carplay; else stop_carplay; fi
            ;;
    esac
    sleep 1
done
