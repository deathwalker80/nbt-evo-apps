#!/bin/sh
# launcher.sh (MINI Sport Plus 0.9.14) - keeps the engine reader dme-most 2 running by itself, so the boost of
# Sport Tile is read at every trip with no command. Started in the background at every boot by ONE line added to
# /opt/conn/bin/start_webserver.sh (the same place and the same way as nbt-aa-tile, which runs so in the F60).
# It never blocks that script (started with '&'); for the first 20 s it only sleeps (09/12: 120 s were too long).
#
# When the reader runs: ONLY while MINI Sport Plus is running AND the engine is running. The plugin writes
# /dev/shmem/MiniSportPlus.engine once a second ("<count> <rpm> <test>", revs from the car, CDS engine.RPMSpeed;
# test 1 = revs of the plugin's TEST file .rpm, never taken as an engine running).
# Count moving and rpm >= 400 -> dme-most run 3600 is started. While it runs this script looks at the file every
# 2 s: count stopped (plugin gone or switched off) or rpm under 400 for 3 looks in a row -> the reader is stopped
# with SIGTERM (it closes the tunnel and ends cleanly, state 4). The reader also ends by itself at 0 rpm.
# So the reader never asks anything with the engine off and never outlives the plugin.
#
# Safety:
#  1. One launcher at a time (/dev/shmem/dme-most-launcher.pid). One reader at a time (this script waits for it).
#  2. Switches, looked at before every start and every 2 s while the reader runs (the reader is stopped at once):
#       /opt/aa/minisportplus.disable, /opt/aa/dme-most.disable, /var/opt/dme-most/DISABLED,
#       an empty file NO-DME-MOST in the root of a USB stick.
#  3. Diagnosis first: a doubtful sign (tester, refusal) makes the reader stop and leave /dev/shmem/dme-most.stop;
#     with that file this script starts nothing more until the head unit restarts.
#     0.9.14: ONE exception. The tunnel of the head unit answering 7F 31 21 ("busy, repeat the request") is a busy
#     tunnel, not a tester: car 11/12/2026 09:38:06 UTC, engine running at 1600 rpm, 41 km/h, after 171 s of reading
#     (state 3 also on 09/12 13:44:10, its NRC not kept). Then this script removes the stop file, logs it and starts the reader
#     again after 10 s (engine running, as always). A run that read for at least 60 s before the refusal resets the
#     count; 3 busy refusals in a row with less than 60 s of reading each -> stop until the head unit restarts, as
#     before. Any other refusal (other NRC, refused readings, no answers) stops as before.
#  4. Reader crashed (exit 9) or could not start (exit 1/2) -> /var/opt/dme-most/DISABLED: never started again.
#  5. No answer from the engine computer (exit 3/4) 3 times in a row -> nothing more until the head unit restarts.
#  6. Boot guard as nbt-aa-tile: 3 boots in a row that did not survive 60 s after the first start -> DISABLED.
#  7. Never stopped with a signal: remove-boot.sh writes /dev/shmem/dme-most-launcher.quit and the launcher ends by
#     itself at its next look (within 40 s: the longest pause is 30 + 5 s after a reader that got no answer). TERM/INT/QUIT/USR1/USR2 are trapped to a plain exit:
#     the QNX sh, killed by an UNtrapped TERM, sends that TERM to its whole process group on the way out (emulator
#     07/12, Q8: 11-13 "Terminated"), and in the car that group is the one of start_webserver.sh.
#
# Files: /opt/aa/dme-most/{dme-most,launcher.sh}, /var/opt/dme-most/{boots,DISABLED,last},
#        /dev/shmem/dme-most-launcher.log (this script), /dev/shmem/dme-most.log (+ .log.1: the run before)
# BENCH (emulator): /dev/shmem/dme-most.demo exists -> "dme-most demo 3600" instead of "run": fake values, no MOST,
#        nothing sent to any control unit; then also test revs (test 1) count as engine running. RAM file: gone at
#        every restart of the head unit.

A=/opt/aa/dme-most
R=$A/dme-most
D=/var/opt/dme-most
C=$D/boots
H=/dev/shmem/MiniSportPlus.engine
STOP=/dev/shmem/dme-most.stop
LOG=/dev/shmem/dme-most-launcher.log
RLOG=/dev/shmem/dme-most.log
RPID=/dev/shmem/dme-most.pid
RRC=/dev/shmem/dme-most.rc
QUIT=/dev/shmem/dme-most-launcher.quit
PIDF=/dev/shmem/dme-most-launcher.pid
DEMO=/dev/shmem/dme-most.demo
MINRPM=400
mkdir -p $D 2>/dev/null

trap '' HUP                      # started by hand from a shell: it goes on when the shell closes (the reader inherits it)
if [ -f $PIDF ]; then exit 0; fi
echo $$ > $PIDF

say() { echo "$(date) $1" >> $LOG; echo "$1" > $D/last 2>/dev/null; }
# ends this launcher. The pid file stays (no other launcher in this boot), except after remove-boot.sh (quit file)
stop_here() {
  say "$1"
  # the launcher decided with the unit up: this boot survived (GUARD is empty before the boot guard is looked at)
  if [ "$GUARD" = 1 ]; then rm -f $C; GUARD=0; fi
  if [ -f $QUIT ]; then rm -f $QUIT $PIDF; fi
  exit 0
}
# a signal (shutdown, someone's kill): the reader is stopped too, then a plain exit (never the default death, see 7.)
P=""
on_signal() {
  if [ -n "$P" ] && [ ! -f $RRC ]; then kill -TERM $P 2>/dev/null; fi
  say "signal received: reader (pid $P) asked to stop, launcher ends (plain exit)"
  exit 0
}
trap on_signal TERM INT QUIT USR1 USR2

# 0 = a switch says stop
switches_ok() {
  if [ -f $QUIT ]; then WHY="quit file (remove-boot.sh or install-boot.sh)"; return 1; fi
  if [ -f /opt/aa/minisportplus.disable ]; then WHY="/opt/aa/minisportplus.disable present"; return 1; fi
  if [ -f /opt/aa/dme-most.disable ]; then WHY="/opt/aa/dme-most.disable present"; return 1; fi
  if [ -f $D/DISABLED ]; then WHY="disabled: $(cat $D/DISABLED)"; return 1; fi
  for f in /mnt/umass*/NO-DME-MOST; do
    if [ -e "$f" ]; then WHY="USB flag $f"; return 1; fi
  done
  return 0
}

# reads the plugin file into HC (count) and HR (rpm); empty when not there. Test revs count as 0 (except in demo)
look() {
  HC=""; HR=""; HT=""
  if [ -f $H ]; then read HC HR HT < $H; fi
  case "$HC" in ''|*[!0-9]*) HC="" ;; esac
  case "$HR" in ''|*[!0-9]*) HR=0 ;; esac
  if [ "$HT" = 1 ] && [ ! -f $DEMO ]; then HR=0; fi
}

say "launcher 0.9.14 started, waiting 20 s"
sleep 20
switches_ok || stop_here "$WHY"
if [ ! -f $R ]; then stop_here "$R missing"; fi

n=0
if [ -f $C ]; then read n < $C; fi
case "$n" in ''|*[!0-9]*) n=0 ;; esac
if [ "$n" -ge 3 ]; then
  echo "$n boots in a row without surviving 60 s after the start: disabled by the boot guard" > $D/DISABLED
  stop_here "boot guard tripped (n=$n)"
fi
GUARD=1
UP=0
FAILS=0
BUSY=0
LASTC=""
say "waiting for MINI Sport Plus and the engine"

while true; do
  switches_ok || stop_here "$WHY"
  if [ -f $STOP ]; then stop_here "reader stopped on a doubtful sign: $(cat $STOP) - nothing more until the head unit restarts"; fi
  if [ ! -f $R ]; then stop_here "$R missing"; fi

  # engine running? the count must have moved since the last look and the revs must be over MINRPM
  look
  if [ -z "$HC" ] || [ "$HC" = "$LASTC" ] || [ "$HR" -lt $MINRPM ]; then
    LASTC=$HC
    sleep 3
    continue
  fi
  LASTC=$HC

  if [ $GUARD = 1 ]; then echo $((n+1)) > $C; fi
  if [ -f $RLOG ]; then mv -f $RLOG $RLOG.1; fi
  rm -f $RPID $RRC
  # the reader in a subshell that leaves its pid and, when it ends, its exit code (no "kill -0" on a pid needed)
  MODE=run
  if [ -f $DEMO ]; then MODE=demo; fi
  ( $R $MODE 3600 </dev/null > $RLOG 2>&1 &
    echo $! > $RPID
    wait $!
    echo $? > $RRC ) &
  sleep 1
  P=""
  if [ -f $RPID ]; then read P < $RPID; fi
  say "reader started: $MODE (pid $P, rpm $HR)"

  BAD=0
  KILLED=0
  RS=0
  while [ ! -f $RRC ]; do
    sleep 2
    UP=$((UP+2))
    RS=$((RS+2))
    if [ $GUARD = 1 ] && [ $UP -ge 60 ]; then rm -f $C; GUARD=0; say "unit up 60 s after the first start: boot guard cleared"; fi
    if [ $KILLED = 1 ]; then
      KW=$((KW+2))
      if [ $KW -ge 20 ]; then
        kill -KILL $P 2>/dev/null
        stop_here "the reader did not end 20 s after SIGTERM: killed (pid $P), nothing more until the head unit restarts"
      fi
      continue
    fi
    if ! switches_ok; then
      if [ -n "$P" ]; then kill -TERM $P 2>/dev/null; fi
      say "$WHY: reader asked to stop"
      STOPWHY=$WHY
      BAD=99
      KILLED=1
      KW=0
      continue
    fi
    look
    if [ -z "$HC" ] || [ "$HC" = "$LASTC" ] || [ "$HR" -lt $MINRPM ]; then BAD=$((BAD+1)); else BAD=0; fi
    LASTC=$HC
    if [ $BAD -ge 3 ]; then
      if [ -n "$P" ]; then kill -TERM $P 2>/dev/null; fi
      say "engine off or plugin not running (count '$HC', rpm $HR): reader asked to stop"
      KILLED=1
      KW=0
    fi
  done
  RC=""
  if [ -f $RRC ]; then read RC < $RRC; fi
  say "reader ended, exit code $RC"
  if [ $BAD = 99 ]; then stop_here "$STOPWHY"; fi

  if [ $GUARD = 1 ]; then rm -f $C; GUARD=0; say "reader ended with the unit up: boot guard cleared"; fi
  # stopped by us (engine off) before any answer: not a failure of the engine computer
  if [ $KILLED = 1 ] && { [ "$RC" = 3 ] || [ "$RC" = 4 ]; }; then RC=0; fi
  case "$RC" in
    0) FAILS=0 ;;
    3|4) FAILS=$((FAILS+1))
         if [ $FAILS -ge 3 ]; then stop_here "no answer from the engine computer 3 times in a row: nothing more until the head unit restarts"; fi
         sleep 30 ;;
    6) # 0.9.14: tunnel busy (7F 31 21) = repeat later; everything else stays a doubtful sign (see 3.)
       if [ $KILLED = 0 ] && grep 'TUNNEL REFUSED:.* 7F 31 21' $RLOG >/dev/null 2>&1; then
         if [ $RS -ge 60 ]; then BUSY=1; else BUSY=$((BUSY+1)); fi
         if [ $BUSY -ge 3 ]; then
           stop_here "tunnel busy (7F 31 21) $BUSY times in a row with less than 60 s of reading: nothing more until the head unit restarts"
         fi
         rm -f $STOP
         say "tunnel busy (7F 31 21) after $RS s of reading ($BUSY in a row): not a tester, stop file removed, new start in 10 s"
         sleep 10
       else
         stop_here "reader stopped on a doubtful sign: $(cat $STOP 2>/dev/null) - nothing more until the head unit restarts"
       fi ;;
    5) stop_here "reader stopped on a doubtful sign: $(cat $STOP 2>/dev/null) - nothing more until the head unit restarts" ;;
    9) echo "reader crashed (exit 9), see $RLOG" > $D/DISABLED
       stop_here "reader crashed: disabled" ;;
    1|2|127) echo "reader could not start (exit $RC), see $RLOG" > $D/DISABLED
       stop_here "reader could not start: disabled" ;;
    *) FAILS=$((FAILS+1))
       if [ $FAILS -ge 3 ]; then stop_here "unexpected exit code $RC 3 times: nothing more until the head unit restarts"; fi
       sleep 30 ;;
  esac
  sleep 5
done
