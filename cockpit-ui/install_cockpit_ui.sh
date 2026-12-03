#!/bin/sh
# VAG AutoTech x GOC installer for the custom virtual cockpit UI: the menu
# opened by three OK presses (vehlog-dash, pages from instruments.conf), the
# CarPlay player (stream-player), the screen supervisor (cluster_screen.sh,
# started from lsd.sh) and VEHLOG.jar. The UI works with or without the
# CarPlay cockpit.
# Usage: install_cockpit_ui.sh {status|install|uninstall}

MODE="${1:-status}"

if [ -f /net/rcc/dev/shmem/backup.mib ] || [ -f /net/rcc/dev/shmem/reboot.mib ] || [ -f /net/rcc/dev/shmem/flash.mib ]; then
    echo "Some process is already running in background, don't interrupt!"
    exit 0
fi

trap '' 2

export PATH=.:/proc/boot:/bin:/usr/bin:/usr/sbin:/sbin:/mnt/app/armle/bin:/mnt/app/armle/sbin:/mnt/app/armle/usr/bin:/mnt/app/armle/usr/sbin
export LD_LIBRARY_PATH=/lib:/mnt/app/root/lib-target:/eso/lib:/mnt/app/usr/lib:/mnt/app/armle/lib:/mnt/app/armle/lib/dll:/mnt/app/armle/usr/lib
unset LD_PRELOAD

OV=""
for medium in /net/mmx/fs/sda0 /fs/sda0 /net/mmx/fs/sdb0 /fs/sdb0 /fs/usb0_0 /fs/usb1_0; do
    if [ -s "$medium/cockpit-ui/fueloverlay.conf" ]; then
        OV="$medium/cockpit-ui"
        break
    fi
done

if [ -z "$OV" ]; then
    echo "FAIL: cockpit-ui not found on SD/USB media"
    trap 2
    exit 1
fi

PERSIST_CONF=/mnt/persist/fueloverlay.conf
PERSIST_PAGES=/mnt/persist/instruments.conf
PLAYER=/mnt/app/navigation/stream-player
PLAYER_BAK=/mnt/app/navigation/stream-player.orig-clustermap
DASH=/mnt/app/navigation/vehlog-dash
SCREEN=/mnt/app/navigation/cluster_screen.sh
SCREEN_LINE='[ -r /mnt/app/navigation/cluster_screen.sh ] && /bin/ksh /mnt/app/navigation/cluster_screen.sh >/tmp/cluster_screen.log 2>&1 & #MIB_CLUSTER_SCREEN'
LSD=/mnt/app/eso/hmi/lsd/lsd.sh
LSD_BAK=/mnt/app/eso/hmi/lsd/lsd.sh.fueloverlay.bak
VEHLOG_JAR=/mnt/app/eso/hmi/lsd/jars/VEHLOG.jar
CM_CONF=/mnt/app/eso/lib/gal_dualscreen/gal_dualscreen.conf

show_status() {
    echo "Cockpit screens status"
    echo "Package: $OV"
    if [ -r "$PERSIST_CONF" ]; then
        echo "Config: installed ($PERSIST_CONF)"
        grep -E '^(mirror_layout|large_rect|sport_rect|classic_rect)=' "$PERSIST_CONF" 2>/dev/null | sed 's/^/  /'
    else
        echo "Config: not installed"
    fi
    if [ -r "$PERSIST_PAGES" ]; then
        echo "Instrument pages ($PERSIST_PAGES, on = on the roller):"
        awk -v mode=list -f "$OV/pages.awk" "$PERSIST_PAGES"
    else
        echo "Instrument pages: not installed"
    fi
    if [ -r /tmp/clustermap_menu_ok ]; then
        echo "Instrument menu: ready (press OK 3 times)"
    else
        echo "Instrument menu: not running"
    fi
    if [ -f "$PLAYER_BAK" ]; then
        echo "Overlay stream-player: installed (original backed up)"
    else
        echo "Overlay stream-player: not installed"
    fi
    if [ -f "$DASH" ] && [ -f "$SCREEN" ]; then
        echo "Instrument menu programs: installed ($DASH, $SCREEN)"
    else
        echo "Instrument menu programs: not installed"
    fi
    if grep -q '#MIB_CLUSTER_SCREEN' "$LSD" 2>/dev/null; then
        echo "Screen supervisor: started from lsd.sh"
    else
        echo "Screen supervisor: not in lsd.sh"
    fi
    echo "Current screen: `cat /tmp/clustermap_mode 2>/dev/null || echo none`"
    if [ -f "$VEHLOG_JAR" ]; then
        echo "Vehicle data reader (VEHLOG.jar): installed ($VEHLOG_JAR)"
    else
        echo "Vehicle data reader (VEHLOG.jar): not installed"
    fi
    if [ -r /tmp/vehlog_telemetry ]; then
        echo "Live values: `cat /tmp/vehlog_telemetry`"
    else
        echo "Live values: none yet"
    fi
}

do_install() {
    echo "Installing the cockpit screens (instrument menu on the roller, car map, CarPlay)..."
    cp "$OV/fueloverlay.conf" "$PERSIST_CONF" 2>/dev/null || {
        echo "FAIL: could not write $PERSIST_CONF"
        return 1
    }
    echo "Installed config: $PERSIST_CONF"
    if [ -s "$OV/instruments.conf" ]; then
        # Pages removed in GEM (Cockpit_UI_pages) stay removed across updates.
        if [ -r "$PERSIST_PAGES" ] &&
           awk -v mode=keep -f "$OV/pages.awk" "$PERSIST_PAGES" "$OV/instruments.conf" > "$PERSIST_PAGES.new" 2>/dev/null &&
           [ -s "$PERSIST_PAGES.new" ]; then
            mv "$PERSIST_PAGES.new" "$PERSIST_PAGES"
        else
            rm -f "$PERSIST_PAGES.new" 2>/dev/null
            cp "$OV/instruments.conf" "$PERSIST_PAGES" 2>/dev/null
        fi
        if [ -s "$PERSIST_PAGES" ]; then
            echo "Installed instrument pages: $PERSIST_PAGES"
            awk -v mode=list -f "$OV/pages.awk" "$PERSIST_PAGES"
        else
            echo "WARNING: could not write $PERSIST_PAGES; the menu shows the battery page only"
        fi
    fi

    BUILT_PLAYER="$OV/bin/stream-player"
    BUILT_JAR="$OV/bin/VEHLOG.jar"
    BUILT_DASH="$OV/bin/vehlog-dash"
    BUILT_SCREEN="$OV/cluster_screen.sh"
    MISSING=0
    [ -s "$BUILT_DASH" ]   || { echo "NOTE: $BUILT_DASH not built yet (run ./build_cockpit_ui.sh player on PC)"; MISSING=1; }
    [ -s "$BUILT_SCREEN" ] || { echo "NOTE: $BUILT_SCREEN missing from the package"; MISSING=1; }
    [ -s "$BUILT_PLAYER" ] || { echo "NOTE: $BUILT_PLAYER not built yet (run ./build_cockpit_ui.sh player on PC)"; MISSING=1; }
    [ -s "$BUILT_JAR" ]    || { echo "NOTE: $BUILT_JAR not built yet (run ./build_cockpit_ui.sh vehlog /path/to/lsd.jar on PC)"; MISSING=1; }

    if [ "$MISSING" -eq 1 ]; then
        echo "Config installed. Build missing binaries on PC, copy to cockpit-ui/bin/ and re-run Install."
        return 0
    fi

    if [ ! -f "$PLAYER" ]; then
        echo "FAIL: the CarPlay cockpit must be installed first ($PLAYER missing)"
        return 1
    fi

    mount -uw /mnt/app 2>/dev/null || { echo "FAIL: could not remount /mnt/app writable"; return 1; }

    [ -f "$PLAYER_BAK" ] || cp -p "$PLAYER" "$PLAYER_BAK" || { mount -ur /mnt/app 2>/dev/null; return 1; }
    cp "$BUILT_PLAYER" "$PLAYER.new" && chmod 755 "$PLAYER.new" && mv "$PLAYER.new" "$PLAYER" || {
        rm -f "$PLAYER.new"
        mount -ur /mnt/app 2>/dev/null
        echo "FAIL: could not replace $PLAYER"
        return 1
    }

    for pair in "$BUILT_DASH:$DASH" "$BUILT_SCREEN:$SCREEN"; do
        src=${pair%%:*}
        dst=${pair#*:}
        cp "$src" "$dst.new" && chmod 755 "$dst.new" && mv "$dst.new" "$dst" || {
            rm -f "$dst.new"
            mount -ur /mnt/app 2>/dev/null
            echo "FAIL: could not install $dst"
            return 1
        }
    done
    echo "Installed: $DASH, $SCREEN"

    cp "$BUILT_JAR" "$VEHLOG_JAR.new" && chmod 644 "$VEHLOG_JAR.new" && mv "$VEHLOG_JAR.new" "$VEHLOG_JAR" || {
        rm -f "$VEHLOG_JAR.new"
        mount -ur /mnt/app 2>/dev/null
        echo "FAIL: could not install $VEHLOG_JAR"
        return 1
    }

    if ! grep -q 'VEHLOG.jar' "$LSD" 2>/dev/null; then
        [ -f "$LSD_BAK" ] || cp -p "$LSD" "$LSD_BAK"
        EXTRA_JARS='$BASE_DIR/lsd/jars/VEHLOG.jar'
        if [ -f /mnt/app/eso/hmi/lsd/jars/NavActiveIgnore.jar ] && ! grep -q 'NavActiveIgnore.jar' "$LSD" 2>/dev/null; then
            EXTRA_JARS="$EXTRA_JARS:"'$BASE_DIR/lsd/jars/NavActiveIgnore.jar'
        fi
        awk -v extra="$EXTRA_JARS" '
            BEGIN { done=0 }
            {
                if (!done && $0 ~ /-Xbootclasspath\/p:/) {
                    sub(/-Xbootclasspath\/p:/, "-Xbootclasspath/p:" extra ":")
                    done=1
                }
                if (!done && $0 ~ /^[ \t]*\$J9[ \t]/) {
                    print "BOOTCLASSPATH=\"$BOOTCLASSPATH -Xbootclasspath/p:" extra "\" #MIB_FUEL_OVERLAY"
                    done=1
                }
                print
            }
        ' "$LSD" > "$LSD.fuel-new" && chmod 755 "$LSD.fuel-new" && mv "$LSD.fuel-new" "$LSD"
    fi

    # Start the screen supervisor once per boot, right after lsd.sh's first line.
    if ! grep -q '#MIB_CLUSTER_SCREEN' "$LSD" 2>/dev/null; then
        [ -f "$LSD_BAK" ] || cp -p "$LSD" "$LSD_BAK"
        awk -v line="$SCREEN_LINE" 'NR == 1 { print; print line; next } { print }' "$LSD" > "$LSD.screen-new" &&
            chmod 755 "$LSD.screen-new" && mv "$LSD.screen-new" "$LSD" &&
            echo "lsd.sh starts $SCREEN at boot"
    fi

    if [ -w "$CM_CONF" ]; then
        sed '/^[ 	]*GAL_PLAYER_DECODER=/d' "$CM_CONF" > "$CM_CONF.new" &&
            echo "GAL_PLAYER_DECODER=sw" >> "$CM_CONF.new" &&
            mv "$CM_CONF.new" "$CM_CONF"
    fi

    sync 2>/dev/null || true
    mount -ur /mnt/app 2>/dev/null
    echo "COCKPIT_UI_INSTALL_OK"
    echo "After the reboot: press OK on the steering wheel 3 times quickly on the cockpit map to open the instrument menu."
    echo "Hold the power button for 10 seconds to reboot the unit."
    return 0
}

do_uninstall() {
    echo "Uninstalling the cockpit screens..."
    rm -f "$PERSIST_CONF" "$PERSIST_PAGES" 2>/dev/null
    mount -uw /mnt/app 2>/dev/null || { echo "FAIL: could not remount /mnt/app writable"; return 1; }
    if [ -f "$PLAYER_BAK" ]; then
        mv "$PLAYER_BAK" "$PLAYER" && echo "Restored original stream-player"
    fi
    if [ -f "$LSD_BAK" ]; then
        mv "$LSD_BAK" "$LSD" && echo "Restored original lsd.sh"
    elif grep -q '#MIB_CLUSTER_SCREEN' "$LSD" 2>/dev/null; then
        grep -v '#MIB_CLUSTER_SCREEN' "$LSD" > "$LSD.screen-new" && chmod 755 "$LSD.screen-new" &&
            mv "$LSD.screen-new" "$LSD" && echo "Removed the screen supervisor from lsd.sh"
    fi
    rm -f "$VEHLOG_JAR" "$DASH" "$SCREEN" 2>/dev/null
    sync 2>/dev/null || true
    mount -ur /mnt/app 2>/dev/null
    echo "COCKPIT_UI_UNINSTALL_OK"
    echo "Hold the power button for 10 seconds to reboot the unit."
    return 0
}

case "$MODE" in
    status)    show_status ;;
    install)   do_install ;;
    uninstall) do_uninstall ;;
    *)         echo "Usage: $0 {status|install|uninstall}"; trap 2; exit 1 ;;
esac
RC=$?
trap 2
exit $RC
