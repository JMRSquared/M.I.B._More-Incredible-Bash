#!/bin/ksh
# SPDX-License-Identifier: GPL-2.0-or-later
# Derived from the M.I.B. showimage script (copyright Mr-MIBonk and contributors).
#
# Shows a full-screen image on the head unit while the setup runs.
# Usage: splash.sh show FILE.png | splash.sh hide

thisdir="$(dirname $0)"
. $thisdir/common.sh

DMDT="on -f mmx /net/mmx/eso/bin/apps/dmdt"
DMRCClient="on -f mmx /net/mmx/eso/bin/apps/DMRCClient"

case "$1" in
show)
	if [[ "$TRAINVERSION" = *MHIG* ]]; then
		export LIBIMG_CFGFILE=/net/mmx/etc/config/img.conf
		on -f mmx /net/mmx/eso/bin/apps/loadandshowimage "$2" &
		$DMRCClient -mv 99 2>> $LOG
		$DMRCClient -mv 99 2>> $LOG
	else
		export LIBIMG_CFGFILE=/net/mmx/etc/imgprocessing.cfg
		on -f mmx /net/mmx/eso/bin/apps/loadandshowimage "$2" >> $LOG &
		$DMDT sc 0 -9 2>> $LOG
	fi
	;;
hide)
	if [[ "$TRAINVERSION" = *MHIG* ]]; then
		export LIBIMG_CFGFILE=/net/mmx/etc/config/img.conf
		on -f mmx /net/mmx/eso/bin/apps/loadandshowimage 1 2 3 4 5 >> $LOG
		$DMRCClient -mv 2>> $LOG
	else
		export LIBIMG_CFGFILE=/net/mmx/etc/imgprocessing.cfg
		/net/mmx/eso/bin/apps/loadandshowimage 1 2 3 4 5 >> $LOG
		$DMDT sb 0 2>> $LOG
	fi
	;;
*)
	echo "Usage: splash.sh show FILE.png | splash.sh hide"
	;;
esac
exit 0
