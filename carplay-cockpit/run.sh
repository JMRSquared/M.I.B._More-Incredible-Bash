#!/bin/sh
# VAG AutoTech x GOC: runs one CarPlay cockpit script from the GEM menu.
# Usage: run.sh <gem-script-name>

ACTION="$1"
if [ -z "$ACTION" ]; then
    echo "FAIL: missing CarPlay cockpit action name"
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
echo -ne "VAG AutoTech x GOC "
cat /net/mmx/fs/sda0/VERSION 2>/dev/null || cat /fs/sda0/VERSION 2>/dev/null || echo ""
echo ""
echo "Never press Back or take out the SD card while a script runs."
echo "Connect a charger or keep the engine running while installing."
echo ""

PKG=""
for medium in /net/mmx/fs/sda0 /fs/sda0 /net/mmx/fs/sdb0 /fs/sdb0 /fs/usb0_0 /fs/usb1_0; do
    if [ -s "$medium/carplay-cockpit/GEM/$ACTION" ]; then
        PKG="$medium/carplay-cockpit"
        break
    fi
done

if [ -z "$PKG" ]; then
    echo "FAIL: carplay-cockpit/GEM/$ACTION was not found on SD/USB media"
    trap 2
    exit 1
fi

/bin/sh "$PKG/GEM/$ACTION"
RC=$?

trap 2
exit $RC
