#!/bin/sh
# Compile-check the app layer for Cortex-M4F (needs arm-none-eabi-gcc on PATH).
# This only checks that the code compiles. It does not run the tests in test_gfx.c.
set -e
OUT="./_build"
mkdir -p "$OUT"
FLAGS="-mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16 -Wall -Wextra -Werror -Wshadow -Wconversion -std=c11 -Os"
arm-none-eabi-gcc $FLAGS -c ../App/gfx.c -o "$OUT/gfx.o"
arm-none-eabi-gcc $FLAGS -c ../App/dash.c -o "$OUT/dash.o"
arm-none-eabi-gcc $FLAGS -I../App -Istubs -c ../App/oled.c -o "$OUT/oled.o"
arm-none-eabi-gcc $FLAGS -I../App -Istubs -c ../App/app.c -o "$OUT/app.o"
arm-none-eabi-gcc $FLAGS -I../App -c test_gfx.c -o "$OUT/test_gfx.o"
arm-none-eabi-size "$OUT/gfx.o" "$OUT/dash.o" "$OUT/oled.o" "$OUT/app.o"
rm -rf "$OUT"
echo "OK: gfx.c, dash.c, oled.c, app.c and the test file compile cleanly"
