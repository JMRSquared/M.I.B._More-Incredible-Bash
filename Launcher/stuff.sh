#!/bin/ksh
# The SD card update (metainfo2.txt -> Launcher/final/finalScript.sh) runs this
# file with $1 = hardware and $2 = the card's path. finalScript.sh is
# checksummed by the update, this file is not, so all the work happens here.

export VOLUME="${2:-/net/mmx/fs/sda0}"
/bin/ksh $VOLUME/setup/splash.sh show $VOLUME/setup/splash/setup.png
/bin/ksh $VOLUME/setup/setup.sh
/bin/ksh $VOLUME/setup/splash.sh hide
