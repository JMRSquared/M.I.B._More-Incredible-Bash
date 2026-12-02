#!/bin/ksh
# SPDX-License-Identifier: GPL-2.0-or-later
# Derived from the M.I.B. launcher scripts (copyright Mr-MIBonk and contributors).
#
# Shared settings for the VAG AutoTech x GOC setup scripts. Sourced, not run.
# $1 of the sourcing script may name the SD card or USB stick it runs from.

export PATH=:/proc/boot:/sbin:/bin:/usr/bin:/usr/sbin:/net/mmx/bin:/net/mmx/usr/bin:/net/mmx/usr/sbin:/net/mmx/sbin:/net/mmx/mnt/app/armle/bin:/net/mmx/mnt/app/armle/sbin:/net/mmx/mnt/app/armle/usr/bin:/net/mmx/mnt/app/armle/usr/sbin
export LD_LIBRARY_PATH=/net/mmx/mnt/app/root/lib-target:/net/mmx/mnt/eso/lib:/net/mmx/eso/lib:/net/mmx/mnt/app/usr/lib:/net/mmx/mnt/app/armle/lib:/net/mmx/mnt/app/armle/lib/dll:/net/mmx/mnt/app/armle/usr/lib
export IPL_CONFIG_DIR=/etc/eso/production

if [ -z "$VOLUME" ]; then
	for v in /net/mmx/fs/sda0 /net/mmx/fs/sdb0 /net/mmx/fs/usb0_0; do
		if [ -f "$v/setup/setup.sh" ]; then VOLUME="$v"; break; fi
	done
fi
[ -n "$VOLUME" ] || VOLUME="/net/mmx/fs/sda0"

BIN="$VOLUME/setup/bin"
TEE="$BIN/tee"
SED="$BIN/sed"
XXD="$BIN/xxd"
SHA1="$BIN/sha1sum"
UDP="on -f rcc $BIN/updatePersistence"
E2P="on -f rcc /net/rcc/usr/apps/modifyE2P"
# Lock files of running jobs live in the head unit's RAM, so they vanish at reboot.
TMP="/net/rcc/dev/shmem"

# The train name (e.g. MHI2_ER_AU37x_P5169 or an MHIG train) from the head unit's EEPROM.
TRAINVERSION="$($E2P r 3A0 19 | $SED -rn 's/^0x\S+\W+(.*?)$/\1/p' | $SED -rn 's:\W*(\S\S)\W*:0x\1\n:pg' | $SED -rn '/^0x/p' | $XXD -r -p | $SED 's/[^a-zA-Z0-9_-]//g' )"

mount -uw "$VOLUME" 2>/dev/null
mkdir -p "$VOLUME/logs" 2>/dev/null
LOG="$VOLUME/logs/setup.log"
VERSION="$(cat "$VOLUME/VERSION" 2>/dev/null)"
