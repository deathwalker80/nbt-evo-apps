#!/bin/sh
# remove-boot.sh (MINI Sport Plus 0.9.10) - takes the start of dme-most out of start_webserver.sh and stops reader and
# launcher. Run INSIDE the omap shell, after:  mount -o remount rw /net/hu-omap/fs/sda0
#   on -f /net/hu-omap/ /bin/sh
#   sh /mnt/umass*/nbt-evo-apps/dme-most/remove-boot.sh
# Quick stop WITHOUT removing anything: echo 1 > /opt/aa/dme-most.disable (the reader stops within 2 s)
#
# The launcher is NOT killed (a killed QNX sh takes its whole process group with it, emulator 07/12 Q8): it gets
# /dev/shmem/dme-most-launcher.quit and ends by itself at its next look, at most 120 s later; the reader is stopped
# at once with SIGTERM (it is a program, not a shell: it closes the tunnel and ends).
# start_webserver.sh: if it is exactly the file written by install-boot.sh (size = "#! /bin/sh" + hook.txt + the copy
# kept before the install), the copy kept before the install is put back as it was; otherwise only the 2 lines of
# the hook are taken out (the rest stays as it is). Either way checked with sh -n before it is put in place.

A=/opt/aa/dme-most
W=/opt/conn/bin/start_webserver.sh
B=$A/start_webserver.sh.before
N=$A/start_webserver.sh.new
U=""
for d in /mnt/umass*; do if [ -d "$d/nbt-evo-apps/dme-most" ]; then U=$d; fi; done
H=$U/nbt-evo-apps/dme-most/hook.txt

if [ ! -d /opt/hmi ]; then echo "ERROR: not in the omap shell (on -f /net/hu-omap/ /bin/sh)"; exit 1; fi
echo 1 > /dev/shmem/dme-most-launcher.quit
pidin | grep 'aa/dme-most/dme-most' | grep -v grep | while read p r; do kill $p; done
echo "OK: reader stopped (if it was running); the launcher ends by itself within 120 s"

if grep 'minisportplus-dme hook' $W >/dev/null 2>&1; then
  USE=""
  if [ -f $B ] && [ -f "$H" ]; then
    SW=$(wc -c < $W); SB=$(wc -c < $B); SH=$(wc -c < "$H")
    SW=$(echo $SW); SB=$(echo $SB); SH=$(echo $SH)
    if [ "$SW" = "$((SB + SH + 11))" ]; then USE=$B; fi
  fi
  if [ -n "$USE" ]; then
    cp $B $N || { echo "ERROR: cannot write $N"; exit 1; }
    echo "OK: start_webserver.sh is the one written by install-boot.sh: the copy from before the install goes back"
  else
    grep -v 'minisportplus-dme hook' $W | grep -v '/opt/aa/dme-most/launcher.sh' > $N || { echo "ERROR: cannot write $N"; exit 1; }
    echo "OK: start_webserver.sh changed after the install: only the 2 lines of the hook are taken out"
  fi
  if grep 'minisportplus-dme hook' $N >/dev/null 2>&1; then echo "ERROR: hook still in the new file: $W not touched"; rm -f $N; exit 1; fi
  if ! sh -n $N; then echo "ERROR: syntax check failed: $W not touched"; rm -f $N; exit 1; fi
  cp $N $W || { echo "ERROR: cannot write $W"; exit 1; }
  rm -f $N
  if grep 'minisportplus-dme hook' $W >/dev/null 2>&1; then echo "ERROR: hook still present in $W"; exit 1; fi
  echo "OK: hook removed from $W ($(echo $(wc -c < $W)) bytes)"
else
  echo "OK: no hook in $W"
fi
rm -f $A/dme-most $A/launcher.sh
rm -rf /var/opt/dme-most
echo "OK: reader, launcher and counters removed (the copy of start_webserver.sh from before the install stays in $A)"
echo "DONE."
