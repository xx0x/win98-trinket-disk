#!/bin/sh
# build.sh - build ../D3W98SE.EXE (freestanding Win32 console program for Windows 98, mingw-w64)
cd "$(dirname "$0")" && exec i686-w64-mingw32-gcc -m32 -Os -march=i586 -mno-sse -ffreestanding -fno-stack-protector \
  -fno-asynchronous-unwind-tables -fno-ident -nostdlib -mno-stack-arg-probe -fno-builtin -Wall -Wno-unused-function \
  d3w98se.c -o ../D3W98SE.EXE \
  -Wl,-e,_start -Wl,--subsystem,console:4.0 -Wl,--major-os-version,4 -Wl,--minor-os-version,0 \
  -Wl,--major-subsystem-version,4 -Wl,--minor-subsystem-version,0 -Wl,--disable-dynamicbase \
  -Wl,--disable-nxcompat -Wl,--disable-reloc-section -s -lkernel32 -luser32 -lgcc
