#!/bin/sh
# VAG AutoTech x GOC: adds or removes one page of the custom virtual cockpit
# UI. The UI picks the change up within a second, no reboot needed.
# Usage: page.sh add|remove NAME | page.sh list
# NAME is the "#id=" of the page in instruments.conf (overview, fuel, mix,
# gearbox, battery).

MODE="$1"
ID="$2"
HERE=`dirname "$0"`
AWK_PROG="$HERE/pages.awk"
PAGES="${PAGES_FILE:-/mnt/persist/instruments.conf}"

export PATH=.:/proc/boot:/bin:/usr/bin:/usr/sbin:/sbin:/mnt/app/armle/bin:/mnt/app/armle/sbin:/mnt/app/armle/usr/bin:/mnt/app/armle/usr/sbin
trap '' 2

echo "VAG AutoTech x GOC `cat "$HERE/../VERSION" 2>/dev/null`"
echo ""

if [ ! -r "$PAGES" ]; then
    echo "The custom virtual cockpit UI is not installed."
    echo "Install it first: Virtual_cockpit_UI > Install or update."
    exit 1
fi

case "$MODE" in
list)
    echo "Cockpit UI pages (on = on the roller):"
    awk -v mode=list -f "$AWK_PROG" "$PAGES"
    exit 0
    ;;
add|remove)
    if [ -z "$ID" ]; then echo "FAIL: no page name given"; exit 1; fi
    ;;
*)
    echo "Usage: page.sh add|remove NAME | page.sh list"
    exit 1
    ;;
esac

if ! awk -v mode=list -f "$AWK_PROG" "$PAGES" | grep -q "^  $ID "; then
    echo "The installed UI has no page called $ID yet."
    echo "Run Virtual_cockpit_UI > Install or update once, then try again."
    exit 1
fi
STATE=`awk -v mode=list -f "$AWK_PROG" "$PAGES" | awk -v id="$ID" '$1 == id { print $2 }'`

if [ "$MODE" = add ] && [ "$STATE" = on ]; then
    echo "The $ID page is already on the roller."
    exit 0
fi
if [ "$MODE" = remove ]; then
    if [ "$STATE" = off ]; then
        echo "The $ID page is already removed."
        exit 0
    fi
    if [ "`awk -v mode=visible -f "$AWK_PROG" "$PAGES"`" -le 1 ]; then
        echo "The $ID page is the last one on the roller, so it stays."
        echo "To remove the whole UI use Virtual_cockpit_UI > Uninstall."
        exit 1
    fi
fi

awk -v mode="$MODE" -v id="$ID" -f "$AWK_PROG" "$PAGES" > "$PAGES.new" &&
    [ -s "$PAGES.new" ] && mv "$PAGES.new" "$PAGES" || {
    rm -f "$PAGES.new" 2>/dev/null
    echo "FAIL: could not write $PAGES"
    exit 1
}
sync

if [ "$MODE" = add ]; then echo "Added the $ID page."; else echo "Removed the $ID page."; fi
echo "The UI shows the change within a second. No reboot needed."
echo ""
echo "Cockpit UI pages (on = on the roller):"
awk -v mode=list -f "$AWK_PROG" "$PAGES"
trap 2
exit 0
