#!/bin/sh
. "`dirname "$0"`/common.sh"
echo "Phone map on the digital cluster: CarPlay cockpit (wired: CarPlay cockpit map, wireless dongle: main-screen mirror)"
CONF="$PKG/gal_dualscreen.conf"
if [ ! -r "$CONF" ]; then
    echo "FAIL: $CONF not found."
    exit 1
fi
sed '/^[ 	#]*CLUSTERMAP_CARPLAY=/d; /^[ 	#]*GAL_PLAYER_DECODER=/d' "$CONF" > "$CONF.new" 2>/dev/null || { rm -f "$CONF.new"; echo "FAIL: cannot write $CONF"; exit 1; }
echo "CLUSTERMAP_CARPLAY=mirror" >> "$CONF.new"
echo "GAL_PLAYER_DECODER=sw" >> "$CONF.new"
mv "$CONF.new" "$CONF" || { rm -f "$CONF.new"; echo "FAIL: cannot update $CONF"; exit 1; }
sh "$PKG/enable_hook.sh" --carplay-mirror
RC=$?
if [ $RC -eq 0 ]; then
    if [ -s "$VOLUME/cockpit-ui/install_cockpit_ui.sh" ] && \
       [ -s "$VOLUME/cockpit-ui/bin/stream-player" ]; then
        echo "Installing the cockpit screens (vehicle screen, car map, CarPlay)..."
        sh "$VOLUME/cockpit-ui/install_cockpit_ui.sh" install || true
    fi
    echo "CarPlay cockpit installed. A wired iPhone shows its cockpit map; through a wireless dongle the main screen is mirrored."
    echo "Hold OK on the steering wheel to switch between the car map and CarPlay."
    echo "Press OK on the steering wheel 3 times quickly to open the vehicle screen; press OK once to close it."
    echo "Hold the power button for 10 seconds to reboot the unit."
else
    echo "CLUSTERMAP_CARPLAY_MIRROR_FAILED (code $RC)."
fi
exit $RC
