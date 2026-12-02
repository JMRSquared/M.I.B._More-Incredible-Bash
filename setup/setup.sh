#!/bin/ksh
# SPDX-License-Identifier: GPL-2.0-or-later
# Derived from the M.I.B. launcher (copyright Mr-MIBonk and contributors).
#
# One-time setup of the VAG AutoTech x GOC GEM menu. The SD card update runs
# it (Launcher/stuff.sh) and the GEM menu runs it again after a firmware
# update, which removes the menu link. It:
#   1. turns Swdlautorun.txt off so the card does not start the update again
#   2. updates GEM to 4.12 when the unit has a known older GEM
#   3. links the menu (esd/Launcher-sda0.esd, or the MHIG one) into GEM
#   4. turns on developer mode so GEM opens

thisdir="$(dirname $0)"
. $thisdir/common.sh

say() { echo "$*" | $TEE -a $LOG; }

if [ -f $TMP/reboot.mib ]; then
	say "Stopped: the unit is about to reboot."
	exit 1
fi

trap '' 2
echo "" >> $LOG
say "VAG AutoTech x GOC setup ($VERSION)"
say "Unit: $TRAINVERSION"

# 1. Swdlautorun.txt
if [ -f $VOLUME/Swdlautorun.txt ]; then
	rm -f $VOLUME/_Swdlautorun.txt
	mv -f $VOLUME/Swdlautorun.txt $VOLUME/_Swdlautorun.txt 2>> $LOG
	say "-- Card autostart turned off (Swdlautorun.txt renamed)"
fi

# Clear the update's records of this card, so the card can be used for an
# update again. It also skips the MOST popup the update otherwise shows.
mount -uw /net/rcc/mnt/efs-persist
touch /net/rcc/mnt/efs-persist/SWDL/skipMostPopup.txt
rm -rf /net/rcc/mnt/efs-persist/SWDL/*.old
rm -rf /net/rcc/mnt/efs-persist/SWDL/Log/service/*
rm -rf /net/rcc/mnt/efs-persist/SWDL/FileCopyInfo/Launcher.info
rm -rf /net/rcc/mnt/efs-persist/SWDL/MainUnit-version2.txt.SWDL.compatibility.txt
say "-- Update records cleared"

# 2. GEM 4.12
mount -uw /net/mmx/mnt/app
GEM412="43024c7ba4c452fc0bda70c9cd91adb28027d494"
OLD_GEMS="3725aad3ed38cd72a132e76908db43b9f49dd19c 017bb1a07c18b671beb0ec1cb66c5f736a9af8ff 0ebe8b0226b27fd9f5124cc406559c5fe84d6e34 ae2645648d0a8dec1500af9df21fc556d91f25d2 752b591b155dd0ade562d327c8476eac2fbec041" # GEM 3.4, 3.5, 3.6, 4.0, 3.3 (MHIG)
JARS=/net/mmx/mnt/app/eso/hmi/lsd/jars
GEMJAR=""
if [ -f $JARS/AppDevelopment.jar ]; then
	GEMJAR="AppDevelopment.jar"
elif [ -f $JARS/GEM.jar ]; then
	GEMJAR="GEM.jar"
else
	say "!! GEM not found on the unit"
fi
if [ -n "$GEMJAR" ]; then
	sum="$($SHA1 $JARS/$GEMJAR | awk '{print $1}')"
	if [ "$sum" = "$GEM412" ]; then
		say "-- GEM 4.12 is already installed"
	else
		old=0
		for s in $OLD_GEMS; do [ "$s" = "$sum" ] && old=1; done
		if [ $old = 1 ]; then
			on -f mmx cp -r $JARS/$GEMJAR $JARS/backup_$GEMJAR 2>> $LOG
			on -f mmx cp -r $VOLUME/setup/gem/GEM412 $JARS/$GEMJAR 2>> $LOG
			say "-- GEM updated to 4.12 (old one kept as backup_$GEMJAR)"
		else
			say "-- GEM left as it is (sha1 $sum)"
		fi
	fi
fi

# 3. Menu link. The link name and the SD path are what GEM already knows.
ENGDEFS=/net/mmx/mnt/app/eso/hmi/engdefs
on -f mmx rm -rf $ENGDEFS/z_Launcher-sda0.esd 2>> $LOG
if [[ "$TRAINVERSION" = *MHIG* ]]; then
	on -f mmx ln -s /net/mmx/fs/sda0/esd/Launcher-MHIG-sda0.esd $ENGDEFS/z_Launcher-sda0.esd 2>> $LOG
else
	on -f mmx ln -s /net/mmx/fs/sda0/esd/Launcher-sda0.esd $ENGDEFS/z_Launcher-sda0.esd 2>> $LOG
fi
say "-- GEM menu linked"

# 4. Developer mode (GEM)
$UDP -key 3221356557 -ns 0 -type b -value 1 2>> $LOG
$UDP -key 1 -ns 0 -type b -value 0 2>> $LOG
say "-- Developer mode on"

say "Setup done. Open GEM and pick VAG AutoTech x GOC."
trap 2
exit 0
