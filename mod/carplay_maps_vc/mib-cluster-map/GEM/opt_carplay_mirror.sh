#!/bin/sh
. "`dirname "$0"`/common.sh"
echo "Phone map on the digital cluster: CarPlay Wireless Mirror mode (SmartBox / generic dongles)"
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
    if [ -s "$VOLUME/mod/carplay_maps_vc/fuel-overlay/install_fuel_overlay.sh" ] && \
       [ -s "$VOLUME/mod/carplay_maps_vc/fuel-overlay/bin/stream-player" ]; then
        echo "Installing the cockpit screens (vehicle screen, car map, CarPlay)..."
        sh "$VOLUME/mod/carplay_maps_vc/fuel-overlay/install_fuel_overlay.sh" install || true
    fi
    echo "CarPlay Wireless Mirror mode installed. Hold OK on the steering wheel to switch: vehicle screen, car map, CarPlay."
    echo "Hold the power button for 10 seconds to reboot the unit."
else
    echo "CLUSTERMAP_CARPLAY_MIRROR_FAILED (code $RC)."
fi
exit $RC
