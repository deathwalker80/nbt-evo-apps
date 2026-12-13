#!/bin/sh
# PC test of EnginePlusData (needs clang++; valgrind if installed)
set -e
cd "$(dirname "$0")"
rm -rf /tmp/engineplus-prova
clang++ -O1 -g -fno-exceptions -fno-rtti -w -DPROVA_HOST prova.cpp -o /tmp/engineplus_data_prova
if command -v valgrind >/dev/null 2>&1; then valgrind -q --error-exitcode=9 /tmp/engineplus_data_prova; else /tmp/engineplus_data_prova; fi
