#!/bin/sh
# PC test of launcher.sh (0.9.15): the launcher runs with its paths moved under a temporary root, a fake reader
# (sleeps, ends with 4 on SIGTERM, never touches anything) and fake plugin files written once a second.
# Usage: sh tests/launcher-pc.sh <scenario>   (A..F, see the case below). Prints the launcher log.
set -u
S=$1
L=$(cd "$(dirname "$0")/.." && pwd)/launcher.sh
T=$(mktemp -d)
mkdir -p $T/opt/aa/dme-most $T/var/opt $T/dev/shmem $T/mnt
sed -e "s#/opt/aa#$T/opt/aa#g" -e "s#/var/opt#$T/var/opt#g" -e "s#/dev/shmem#$T/dev/shmem#g" -e "s#/mnt/umass#$T/mnt/umass#g" \
    -e "s#^sleep 20#sleep 2#" $L > $T/opt/aa/dme-most/launcher.sh
cat > $T/opt/aa/dme-most/dme-most <<'R'
#!/bin/sh
echo "fake reader $*"
trap 'echo "fake reader: TERM"; exit 4' TERM
i=0; while [ $i -lt 600 ]; do sleep 1; i=$((i+1)); done
exit 0
R
chmod 755 $T/opt/aa/dme-most/dme-most
# plugin file writer: battito FILE RPM TEST SECONDS (count moves once a second, then stops)
battito() { ( c=1; while [ $c -le $4 ]; do echo "$c $2 $3" > $T/dev/shmem/$1; c=$((c+1)); sleep 1; done ) & }
case $S in
  A) battito EnginePlus.engine 1500 0 14 ;;                                   # Engine Plus alone, 14 s, then stops
  B) battito MiniSportPlus.engine 1500 0 14 ;;                                # Sport Plus alone (as 0.9.14)
  C) battito MiniSportPlus.engine 1500 0 8; battito EnginePlus.engine 1600 0 20 ;;  # both, Sport Plus stops first
  D) echo 1 > $T/opt/aa/engineplus.disable; battito EnginePlus.engine 1500 0 20
     ( sleep 12; echo 1 > $T/opt/aa/minisportplus.disable ) & ;;             # its switch: never; both switches: end
  E) battito EnginePlus.engine 2500 1 14 ;;                                   # test revs: never
  F) echo 1 > $T/opt/aa/minisportplus.disable; battito MiniSportPlus.engine 1500 0 10; battito EnginePlus.engine 300 0 10 ;;
     # Sport Plus switched off, Engine Plus under 400 rpm: never
esac
timeout 32 dash $T/opt/aa/dme-most/launcher.sh
sleep 1
echo "== $S"; sed 's/^[A-Z][a-z][a-z] [A-Z][a-z][a-z] [ 0-9]* [0-9:]* [A-Z]* [0-9]* //' $T/dev/shmem/dme-most-launcher.log
pkill -f "$T/opt/aa/dme-most/dme-most" 2>/dev/null
rm -rf $T
