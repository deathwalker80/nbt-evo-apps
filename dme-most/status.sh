#!/bin/sh
# status.sh (MINI Sport Plus 0.9.10) - state of the automatic reader. Only reads. omap shell:
#   sh /mnt/umass*/nbt-evo-apps/dme-most/status.sh
W=/opt/conn/bin/start_webserver.sh
echo "== hook";        grep -n 'minisportplus-dme hook\|/opt/aa/dme-most/launcher.sh' $W
echo "== files";       ls -l /opt/aa/dme-most/ /var/opt/dme-most/ 2>&1
echo "== switches";    ls -l /opt/aa/minisportplus.disable /opt/aa/dme-most.disable /var/opt/dme-most/DISABLED /dev/shmem/dme-most.stop /dev/shmem/dme-most-launcher.quit /dev/shmem/dme-most-launcher.pid 2>&1
echo "== last";        cat /var/opt/dme-most/last 2>&1
echo "== processes";   pidin | grep 'dme-most' | grep -v grep
echo "== plugin file"; cat /dev/shmem/MiniSportPlus.engine 2>&1
echo "== reader file"; cat /dev/shmem/MiniSport.dme 2>&1
echo "== launcher log"; cat /dev/shmem/dme-most-launcher.log 2>&1
echo "== reader log (last 15 lines)"; tail -15 /dev/shmem/dme-most.log 2>&1
