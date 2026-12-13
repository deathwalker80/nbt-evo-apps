#!/bin/sh
# Runs test/host.cpp on the PC and draws the pages it produced (apps/EnginePlus/test/out/*.png).
set -e
cd "$(dirname "$0")/.."
D=/opt/hmi/ID5/data/ro/Plugins/EnginePlus
mkdir -p $D && cp ../../usb/nbt-evo-apps/pacchetti/EnginePlus/* $D/
mkdir -p /dev/shmem /var/opt /var/opt/hmi/data/rw test/out
rm -rf /dev/shmem/EnginePlus.* /var/opt/hmi/data/rw/EnginePlus test/out/*
echo "LOG OF THE START BEFORE" > /dev/shmem/EnginePlus.log      # 0.1.6: must become EnginePlus.log.1
clang++ -O1 -fno-exceptions -fno-rtti -w test/host.cpp -o /tmp/engineplus_host
/tmp/engineplus_host
echo "== log"; cat /dev/shmem/EnginePlus.log
if [ "$(cat /dev/shmem/EnginePlus.log.1)" = "LOG OF THE START BEFORE" ] && ! grep -q "START BEFORE" /dev/shmem/EnginePlus.log; then
  echo "== log of the start before kept as .1: OK"; else echo "== log of the start before kept as .1: WRONG"; fi
python3 test/preview.py test/out
rm -rf /opt/hmi /dev/shmem/EnginePlus.* /var/opt/engineplus.starts /dev/shmem/MiniSport.dme /var/opt/hmi/data/rw/EnginePlus
