#!/bin/sh
# CarPlay cockpit for a wireless dongle: the main-screen mirror only, with
# CarPlay's own settings left stock. Entry 14 also offers the iPhone the
# cockpit screen (for a cable); a smartBox-2173 dongle did not connect with
# that offer, and connected with the mirror alone (RS3 8V2, 2026-11-30).
. "`dirname "$0"`/common.sh"
echo "Phone map on the digital cluster: CarPlay cockpit, dongle only (main-screen mirror, stock CarPlay)"
CONF="$PKG/gal_dualscreen.conf"
if [ ! -r "$CONF" ]; then
    echo "FAIL: $CONF not found."
    exit 1
fi
sed '/^[ 	#]*CLUSTERMAP_CARPLAY=/d; /^[ 	#]*GAL_PLAYER_DECODER=/d' "$CONF" > "$CONF.new" 2>/dev/null || { rm -f "$CONF.new"; echo "FAIL: cannot write $CONF"; exit 1; }
echo "CLUSTERMAP_CARPLAY=dongle" >> "$CONF.new"
echo "GAL_PLAYER_DECODER=sw" >> "$CONF.new"
mv "$CONF.new" "$CONF" || { rm -f "$CONF.new"; echo "FAIL: cannot update $CONF"; exit 1; }
sh "$PKG/enable_hook.sh" --carplay-dongle
RC=$?
if [ $RC -eq 0 ]; then
    if [ -s "$VOLUME/mod/carplay_maps_vc/fuel-overlay/install_fuel_overlay.sh" ] && \
       [ -s "$VOLUME/mod/carplay_maps_vc/fuel-overlay/bin/stream-player" ]; then
        echo "Installing the cockpit screens (instrument menu, car map, CarPlay)..."
        sh "$VOLUME/mod/carplay_maps_vc/fuel-overlay/install_fuel_overlay.sh" install || true
    fi
    echo "CarPlay cockpit installed for a wireless dongle: the main screen is mirrored on the cockpit."
    echo "A phone on a cable is mirrored too; use 14 instead for the CarPlay cockpit map on a cable."
    echo "On the iPhone, Settings > General > CarPlay > the car > Forget This Car, then connect again."
    echo "Hold OK on the steering wheel to switch between the car map and CarPlay."
    echo "Turn the steering-wheel roller to open the vehicle screen; press OK to close it."
    echo "Hold the power button for 10 seconds to reboot the unit."
else
    echo "CLUSTERMAP_CARPLAY_DONGLE_FAILED (code $RC)."
fi
exit $RC
