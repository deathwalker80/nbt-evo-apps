#!/bin/sh
# install-boot.sh (MINI Sport Plus 0.9.15) - the engine reader dme-most 2 starts by itself at every boot and reads
# the engine for Sport Tile and MINI Engine Plus while MINI Sport Plus or MINI Engine Plus runs and the engine runs
# (see launcher.sh). Nothing to type later.
# Run INSIDE the omap shell, after:  mount -o remount rw /net/hu-omap/fs/sda0
#   on -f /net/hu-omap/ /bin/sh
#   sh /mnt/umass*/nbt-evo-apps/dme-most/install-boot.sh
#
# What it changes (and nothing else):
#   - copies dme-most and launcher.sh to /opt/aa/dme-most/ (size of dme-most checked against dme-most.size)
#   - keeps the CURRENT /opt/conn/bin/start_webserver.sh as /opt/aa/dme-most/start_webserver.sh.before
#   - writes a new start_webserver.sh = "#! /bin/sh" + the 2 lines of hook.txt + the current file, unchanged
#     (the nbt-aa-tile hook already there stays as it is); checked with "sh -n" before it is put in place;
#     if anything fails, the current file stays
#   - stops the launcher and the reader of this boot first, if they run (quit file, at most 60 s)
#   - starts the launcher now (it waits 20 s, then starts the reader only with MINI Sport Plus or MINI Engine Plus
#     and the engine running)
# Removal: remove-boot.sh (puts back the file kept before the install, or takes out only the 2 lines of this hook if
# start_webserver.sh changed in the meantime). Quick stop: echo 1 > /opt/aa/dme-most.disable

U=""
for d in /mnt/umass*; do if [ -d "$d/nbt-evo-apps/dme-most" ]; then U=$d; fi; done
if [ -z "$U" ]; then echo "ERROR: no USB stick with a nbt-evo-apps/dme-most folder found in /mnt"; exit 1; fi
S=$U/nbt-evo-apps/dme-most
A=/opt/aa/dme-most
W=/opt/conn/bin/start_webserver.sh
B=$A/start_webserver.sh.before
N=$A/start_webserver.sh.new

if [ ! -d /opt/hmi ]; then echo "ERROR: not in the omap shell (on -f /net/hu-omap/ /bin/sh)"; exit 1; fi
for f in dme-most dme-most.size launcher.sh hook.txt; do
  if [ ! -f $S/$f ]; then echo "ERROR: missing $S/$f"; exit 1; fi
done
read WANT < $S/dme-most.size
HAVE=$(wc -c < $S/dme-most)
HAVE=$(echo $HAVE)
if [ "$HAVE" != "$WANT" ]; then echo "ERROR: dme-most on the stick is $HAVE bytes, dme-most.size says $WANT: stopping"; exit 1; fi
if [ ! -f $W ]; then echo "ERROR: $W not found: different software, stopping"; exit 1; fi

mkdir -p $A || { echo "ERROR: cannot create $A (did you run mount -o remount rw?)"; exit 1; }
# a running program can not be overwritten ("Resource busy": car 09/12, engine on) and sh reads launcher.sh while it
# runs: the launcher of this boot is asked to end (quit file, as remove-boot.sh) and it stops the reader first.
# It looks at the quit file within 40 s; after 60 s a pid file still there is the one of a launcher already ended.
Q=/dev/shmem/dme-most-launcher.quit
PF=/dev/shmem/dme-most-launcher.pid
reader_runs() { pidin | grep 'aa/dme-most/dme-most' | grep -v grep >/dev/null; }
if [ -f $PF ] || reader_runs; then
  echo 1 > $Q
  echo "OK: launcher asked to end, waiting for it and the reader (at most 60 s)"
  n=0
  while [ $n -lt 30 ]; do
    if [ ! -f $PF ] && ! reader_runs; then break; fi
    sleep 2
    n=$((n+1))
  done
  if reader_runs; then
    pidin | grep 'aa/dme-most/dme-most' | grep -v grep | while read p r; do kill $p; done
    sleep 5
  fi
  if reader_runs; then rm -f $Q; echo "ERROR: the reader is still running: nothing changed (reboot and run this again)"; exit 1; fi
  if [ -f $PF ]; then rm -f $PF; echo "OK: pid file of a launcher already ended removed"; fi
  echo "OK: launcher and reader stopped after $((n*2)) s"
fi
cp $S/dme-most $A/dme-most || { echo "ERROR: copy of dme-most failed"; exit 1; }
chmod 755 $A/dme-most
HAVE=$(wc -c < $A/dme-most)
HAVE=$(echo $HAVE)
if [ "$HAVE" != "$WANT" ]; then rm -f $A/dme-most; echo "ERROR: wrong copy of dme-most ($HAVE bytes): removed, stopping"; exit 1; fi
cp $S/launcher.sh $A/launcher.sh || { echo "ERROR: copy of launcher.sh failed"; exit 1; }
echo "OK: dme-most ($WANT bytes) and launcher.sh in $A"

if grep 'minisportplus-dme hook' $W >/dev/null 2>&1; then
  echo "OK: hook already in $W, not touched"
else
  cp $W $B || { echo "ERROR: copy of start_webserver.sh failed, stopping"; exit 1; }
  echo "OK: current start_webserver.sh kept in $B"
  { echo '#! /bin/sh'; cat $S/hook.txt; cat $B; } > $N || { echo "ERROR: cannot write $N"; exit 1; }
  if ! sh -n $N; then echo "ERROR: syntax check of the new file failed: nothing changed"; rm -f $N; exit 1; fi
  echo "OK: new start_webserver.sh passes sh -n"
  # cp over the existing file: its permissions stay as they are (no chmod)
  cp $N $W || { cp $B $W; echo "ERROR: replacing $W failed, previous file put back"; exit 1; }
  rm -f $N
  if grep 'minisportplus-dme hook' $W >/dev/null 2>&1; then echo "OK: hook in place"; else
    cp $B $W; echo "ERROR: hook not found after the copy, previous file put back"; exit 1; fi
fi

mkdir -p /var/opt/dme-most
rm -f /var/opt/dme-most/DISABLED /var/opt/dme-most/boots /dev/shmem/dme-most-launcher.quit
if [ -f /dev/shmem/dme-most-launcher.pid ]; then
  echo "OK: a launcher is already running in this boot (it goes on with the new files)"
else
  /bin/sh $A/launcher.sh </dev/null >/dev/null 2>&1 &
  echo "OK: launcher started now"
fi
echo ""
echo "DONE. From now on, at every boot: 20 s after the start the launcher waits for MINI Sport Plus or MINI Engine"
echo "Plus and the engine, then reads. Status: sh $S/status.sh"
