#!/bin/sh
# PC tests of dme-most 2 (HOST build with the stand-in library of tests/host_fake.c). Usage: sh tests/prove.sh <binary>
B=$1
run() { m=$1; shift; echo "=== $* [$m]"; DME_FAKE=$m timeout 200 $B "$@" > /tmp/o.txt 2>&1; rc=$?
  grep -v dlsym /tmp/o.txt | grep -E "^dme-most|^DEMO|^\[end\]|RESULT|FAKE exit|\[stop\]|\[pid|REFUSED|NOT STARTED|It starts|ERROR|runtime error|Sanitizer|\[file\]|\[demo\]|\[t +(10|19)\]"
  echo "exit $rc | file: $(cat /tmp/MiniSport.dme 2>/dev/null) | stop file: $(cat /tmp/dme-most.stop 2>/dev/null)"; }
rm -f /tmp/MiniSport.dme /tmp/MiniSport.dme.tmp /tmp/dme-most.stop
run up ping
run up run 20
run car70 run 20
run regen run 12
run slow run 20
run engine-off run 12
run engine-off-mid run 20
run no-ambient run 12
run no-target run 12
run silent ping
rm -f /tmp/dme-most.stop; run tester-mid run 20
run up run 12          # the stop file of the run before is still there: must not start
run up ping            # the same for ping
rm -f /tmp/dme-most.stop; run tester-start run 20
rm -f /tmp/dme-most.stop; run silent-mid run 20
rm -f /tmp/dme-most.stop; run silent run 12
rm -f /tmp/dme-most.stop; run refused-mid run 20
rm -f /tmp/dme-most.stop; run refused run 12
rm -f /tmp/dme-most.stop
run up demo 9          # wrong argument
run up frobnicate
