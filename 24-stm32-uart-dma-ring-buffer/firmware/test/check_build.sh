#!/bin/sh
# Compile-check the app layer for Cortex-M4F (needs arm-none-eabi-gcc on PATH).
# This only checks that the code compiles. It does not run the tests in test_rx.c.
set -e
OUT="./_build"
mkdir -p "$OUT"
FLAGS="-mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16 -Wall -Wextra -Werror -Wshadow -Wconversion -std=c11 -Os"
arm-none-eabi-gcc $FLAGS -c ../App/rxring.c -o "$OUT/rxring.o"
arm-none-eabi-gcc $FLAGS -c ../App/frame.c -o "$OUT/frame.o"
arm-none-eabi-gcc $FLAGS -I../App -Istubs -c ../App/app.c -o "$OUT/app.o"
arm-none-eabi-gcc $FLAGS -I../App -c test_rx.c -o "$OUT/test_rx.o"
arm-none-eabi-size "$OUT/rxring.o" "$OUT/frame.o" "$OUT/app.o"
rm -rf "$OUT"
echo "OK: rxring.c, frame.c, app.c and the test file compile cleanly"
