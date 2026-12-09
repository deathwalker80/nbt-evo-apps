#!/bin/sh
# builds dme-most for QNX 6.5 ARM (NBT EVO) with plain clang + ld.lld: the recipe of nbt-aa-tile (same crt0.S,
# same link-only libc stub, same flags), whose program runs in the car. At run time the head unit's own
# libc.so.3 and ldqnx.so.2 are used.
set -e
cd "$(dirname "$0")/.."
mkdir -p out out/obj
CF="--target=armv7a-unknown-linux-gnueabi -mfloat-abi=soft -marm -O2 -ffreestanding -fno-builtin -mno-unaligned-access"
clang $CF -c build/crt0.S -o out/obj/crt0.o
clang $CF -fPIC -c build/libc_stub.c -o out/obj/libc_stub.o
ld.lld -shared -soname libc.so.3 -o out/obj/libc.so.3 out/obj/libc_stub.o
clang $CF -Wall -c dme_most.c -o out/obj/dme_most.o
ld.lld --hash-style=sysv -z norelro -z nognustack --no-rosegment -z max-page-size=0x1000 \
  --image-base=0x100000 --dynamic-linker=/usr/lib/ldqnx.so.2 -e _start \
  -o out/dme-most out/obj/crt0.o out/obj/dme_most.o out/obj/libc.so.3
wc -c < out/dme-most | tr -d ' ' > out/dme-most.size
echo "built out/dme-most ($(cat out/dme-most.size) bytes)"
( cd out && sha256sum dme-most | tee dme-most.sha256 )
