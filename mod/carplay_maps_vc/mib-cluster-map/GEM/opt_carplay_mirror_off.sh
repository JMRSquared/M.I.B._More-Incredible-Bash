#!/bin/sh
# Undoes "14. CarPlay Wireless Mirror": removes the cockpit screens (vehicle
# screen, screen supervisor, VEHLOG.jar) and the mirror hook, and leaves
# CarPlay stock, as "3. CarPlay map OFF" does. The Android Auto map stays.
. "`dirname "$0"`/common.sh"
echo "Phone map on the digital cluster: uninstall CarPlay Wireless Mirror"
CONF="$PKG/gal_dualscreen.conf"
if [ ! -r "$CONF" ]; then
    echo "FAIL: $CONF not found."
    exit 1
fi

OV_INSTALL="$VOLUME/mod/carplay_maps_vc/fuel-overlay/install_fuel_overlay.sh"
if [ -s "$OV_INSTALL" ]; then
    sh "$OV_INSTALL" uninstall || echo "WARNING: removing the cockpit screens reported a problem; carrying on."
else
    echo "WARNING: $OV_INSTALL not found; the cockpit screens were not removed."
fi

# Mirror mode forced the software decoder; give the choice back to the installer.
sed '/^[ 	#]*CLUSTERMAP_CARPLAY=/d; /^[ 	]*GAL_PLAYER_DECODER=/d' "$CONF" > "$CONF.new" 2>/dev/null || { rm -f "$CONF.new"; echo "FAIL: cannot write $CONF"; exit 1; }
echo "CLUSTERMAP_CARPLAY=0" >> "$CONF.new"
echo "GAL_PLAYER_DECODER=auto" >> "$CONF.new"
mv "$CONF.new" "$CONF" || { rm -f "$CONF.new"; echo "FAIL: cannot update $CONF"; exit 1; }

sh "$PKG/enable_hook.sh" --no-carplay
RC=$?
if [ $RC -eq 0 ]; then
    rm -f /tmp/clustermap_mode /tmp/clustermap_carplay_up /tmp/clustermap_carplay_owner 2>/dev/null
    echo "CarPlay Wireless Mirror uninstalled. CarPlay is stock again; the Android Auto map is kept."
    echo "Hold the power button for 10 seconds to reboot the unit."
else
    echo "CLUSTERMAP_CARPLAY_MIRROR_OFF_FAILED (code $RC)."
fi
exit $RC
