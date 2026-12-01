#!/bin/sh
# Compile-check the app layer for Cortex-M4F (needs arm-none-eabi-gcc on PATH).
# This only checks that the code compiles. It does not run the tests in test_freq_meter.c.
set -e
OUT="./_build"
mkdir -p "$OUT"
FLAGS="-mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16 -Wall -Wextra -Werror -Wshadow -Wconversion -std=c11 -Os"
arm-none-eabi-gcc $FLAGS -c ../App/freq_meter.c -o "$OUT/freq_meter.o"
arm-none-eabi-gcc $FLAGS -I../App -Istubs -c ../App/app.c -o "$OUT/app.o"
arm-none-eabi-gcc $FLAGS -I../App -c test_freq_meter.c -o "$OUT/test_freq_meter.o"
arm-none-eabi-size "$OUT/freq_meter.o" "$OUT/app.o"
rm -rf "$OUT"
echo "OK: freq_meter.c, app.c and the test file compile cleanly"
