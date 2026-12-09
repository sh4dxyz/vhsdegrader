#!/bin/sh
# Builds the offline DSP test with a plain C/C++ compiler: tests/build_test.sh [CC] [CXX]
set -e
CC=${1:-cc}; CXX=${2:-c++}
cd "$(dirname "$0")/.."
mkdir -p out/obj
for d in g72x gsm lpc10; do for f in Source/DSP/ref/$d/*.c; do $CC -c -O2 -w -ISource/DSP/ref/$d -o out/obj/$(basename "$f" .c)_$d.o "$f"; done; done
$CXX -O2 -std=c++17 -o out/dsp_test tests/dsp_test.cpp Source/DSP/RefCodecs.cpp out/obj/*.o
