#!/bin/sh
. "`dirname "$0"`/common.sh"
echo "Phone map on the digital cluster: CarPlay map OFF (stock CarPlay for wireless adapters)"
CONF="$PKG/gal_dualscreen.conf"
if [ ! -r "$CONF" ]; then
    echo "FAIL: $CONF not found."
    exit 1
fi
sed '/^[ 	#]*CLUSTERMAP_CARPLAY=/d' "$CONF" > "$CONF.new" 2>/dev/null || { rm -f "$CONF.new"; echo "FAIL: cannot write $CONF"; exit 1; }
echo "CLUSTERMAP_CARPLAY=0" >> "$CONF.new"
mv "$CONF.new" "$CONF" || { rm -f "$CONF.new"; echo "FAIL: cannot update $CONF"; exit 1; }
sh "$PKG/enable_hook.sh" --no-carplay
RC=$?
[ $RC -eq 0 ] && cockpit_ui_refresh
if [ $RC -eq 0 ]; then
    echo "CarPlay map switched OFF (Android Auto map kept)."
    echo "Hold the power button for 10 seconds to reboot the unit."
else
    echo "CLUSTERMAP_CARPLAY_OFF_FAILED (code $RC)."
fi
exit $RC
