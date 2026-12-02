#!/bin/sh
# GEM: link the menu again (needed after a firmware update) and turn on developer mode.
export GEM=1
exec /bin/ksh /net/mmx/fs/sda0/setup/setup.sh
