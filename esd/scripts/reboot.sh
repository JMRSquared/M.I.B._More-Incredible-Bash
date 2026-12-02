#!/bin/sh
# GEM: reboot the head unit.
for f in flash backup rccd svm vim ambient; do
	if [ -f /net/rcc/dev/shmem/$f.mib ]; then
		echo "Another job is still running. Wait until it finishes."
		exit 0
	fi
done
export GEM=1
echo "VAG AutoTech x GOC $(cat /net/mmx/fs/sda0/VERSION 2>/dev/null)"
echo ""
echo "Rebooting the head unit in 10 seconds..."
exec /bin/ksh /net/mmx/fs/sda0/setup/reboot.sh 10
