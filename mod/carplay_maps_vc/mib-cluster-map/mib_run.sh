#!/bin/sh
# Shared M.I.B. GEM runner for MacsInSpace/mib-cluster-map (v1.2.15)
# Usage: mib_run.sh <gem-script-name>

ACTION="$1"
if [ -z "$ACTION" ]; then
    echo "FAIL: missing ClusterMap action name"
    exit 1
fi

if [ -f /net/rcc/dev/shmem/backup.mib ] || [ -f /net/rcc/dev/shmem/reboot.mib ] || [ -f /net/rcc/dev/shmem/flash.mib ]; then
    echo "Some process is already running in background, don't interrupt!"
    exit 0
fi

trap '' 2

export PATH=.:/proc/boot:/bin:/usr/bin:/usr/sbin:/sbin:/mnt/app/media/gracenote/bin:/mnt/app/armle/bin:/mnt/app/armle/sbin:/mnt/app/armle/usr/bin:/mnt/app/armle/usr/sbin
export LD_LIBRARY_PATH=/lib:/mnt/app/root/lib-target:/eso/lib:/mnt/app/usr/lib:/mnt/app/armle/lib:/mnt/app/armle/lib/dll:/mnt/app/armle/usr/lib
unset LD_PRELOAD

export GEM=1
echo -ne "M.I.B. - More Incredible Bash "
cat /net/mmx/fs/sda0/VERSION 2>/dev/null || cat /fs/sda0/VERSION 2>/dev/null || echo ""
echo "NOT FOR COMMERCIAL USE - IF YOU BOUGHT THIS YOU GOT RIPPED OFF"
echo ""
echo "NOTE: NEVER interrupt the process with -Back- button or removing SD Card!!!"
echo "CAUTION: Ensure external power is connected during any modification!"
echo "All you do and use at your own risk!"
echo ""

PKG=""
for medium in /net/mmx/fs/sda0 /fs/sda0 /net/mmx/fs/sdb0 /fs/sdb0 /fs/usb0_0 /fs/usb1_0; do
    if [ -s "$medium/mod/carplay_maps_vc/mib-cluster-map/GEM/$ACTION" ]; then
        PKG="$medium/mod/carplay_maps_vc/mib-cluster-map"
        break
    fi
done

if [ -z "$PKG" ]; then
    echo "FAIL: mod/carplay_maps_vc/mib-cluster-map/GEM/$ACTION was not found on SD/USB media"
    trap 2
    exit 1
fi

/bin/sh "$PKG/GEM/$ACTION"
RC=$?

trap 2
exit $RC
