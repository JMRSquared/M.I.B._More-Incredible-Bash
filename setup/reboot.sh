#!/bin/ksh
# SPDX-License-Identifier: GPL-2.0-or-later
# Derived from the M.I.B. reboot script (copyright Mr-MIBonk and contributors).
#
# Reboots the head unit. Usage: reboot.sh [seconds]

thisdir="$(dirname $0)"
. $thisdir/common.sh

if [ -f $TMP/reboot.mib ]; then
	echo "A reboot is already on its way."
	exit 0
fi
trap '' 2
touch $TMP/reboot.mib
sync; sync; sync
sleep ${1:-0}
echo "Rebooting now..." | $TEE -a $LOG
if [[ "$TRAINVERSION" = *MHIG* ]]; then
	echo "The buttons stop working now and the screen may turn off. The reboot takes about 60 seconds." | $TEE -a $LOG
	on -f mmx slay -f j9
else
	on -f rcc /usr/apps/mib2_ioc_flash reboot 2>> $LOG
fi
exit 0
