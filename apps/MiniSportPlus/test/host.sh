#!/bin/sh
# Runs test/host.cpp on the PC and draws the pages it produced (apps/MiniSportPlus/test/out/*.png).
# It needs the plugin folder of the car on the PC: it creates /opt/hmi/ID5/data/ro/Plugins/MiniSportPlus with the
# files of the package for the run and removes it afterwards (root needed). Nothing of /opt/aa is touched.
set -e
cd "$(dirname "$0")/.."
D=/opt/hmi/ID5/data/ro/Plugins/MiniSportPlus
mkdir -p $D && cp ../../usb/nbt-evo-apps/pacchetti/MiniSportPlus/* $D/
mkdir -p /dev/shmem /var/opt test/out
rm -f /dev/shmem/MiniSportPlus.* test/out/*
clang++ -O1 -DMSP_PROVE=1 -fno-exceptions -fno-rtti -w test/host.cpp -o /tmp/minisportplus_host
/tmp/minisportplus_host
echo "== log"; cat /dev/shmem/MiniSportPlus.log
rm -rf /opt/hmi /dev/shmem/MiniSportPlus.* /var/opt/minisportplus.starts /var/opt/minisportplus.scale /dev/shmem/MiniSport.dme /dev/shmem/MiniSportPlus.rpm /dev/shmem/MiniSportPlus.fast /dev/shmem/MiniSportPlus.random /dev/shmem/MiniSportPlus.boost /dev/shmem/MiniSportPlus.engine
python3 preview.py test/out
