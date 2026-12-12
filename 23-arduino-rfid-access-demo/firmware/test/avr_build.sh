#!/bin/sh
# Optional full build for the ATmega328P with the real Arduino AVR core, without the IDE.
# Not run by check_syntax.sh because it needs the Arduino AVR core installed.
#
#   AVR_BIN=<folder with avr-g++>  AVR_CORE=<.../packages/arduino/hardware/avr/1.8.8>  sh avr_build.sh
#
# The Arduino IDE or arduino-cli does the same job; this script only exists so the
# build can be repeated with nothing but the compiler and the core sources.
set -e
: "${AVR_BIN:?set AVR_BIN to the folder holding avr-g++}"
: "${AVR_CORE:?set AVR_CORE to the Arduino AVR core folder}"
OUT=build
rm -rf "$OUT"
mkdir -p "$OUT/core"
MCU="-mmcu=atmega328p -DF_CPU=16000000L -DARDUINO=10607 -DARDUINO_AVR_NANO -DARDUINO_ARCH_AVR"
INC="-I$AVR_CORE/cores/arduino -I$AVR_CORE/variants/eightanaloginputs -I$AVR_CORE/variants/standard -I$AVR_CORE/libraries/SPI/src -I$AVR_CORE/libraries/EEPROM/src -I../rfid_access"
BASE="-c -Os -ffunction-sections -fdata-sections -flto -fno-fat-lto-objects $MCU $INC"
CF="$BASE -w"
CXXF="$CF -std=gnu++11 -fpermissive -fno-exceptions -fno-threadsafe-statics -Wno-error=narrowing"
SKF="$BASE -std=gnu++11 -fno-exceptions -fno-threadsafe-statics -Wall -Wextra -Werror"
for f in "$AVR_CORE"/cores/arduino/*.c; do "$AVR_BIN/avr-gcc" $CF -std=gnu11 "$f" -o "$OUT/core/$(basename "$f").o"; done
for f in "$AVR_CORE"/cores/arduino/*.cpp; do "$AVR_BIN/avr-g++" $CXXF "$f" -o "$OUT/core/$(basename "$f").o"; done
for f in "$AVR_CORE"/cores/arduino/*.S; do "$AVR_BIN/avr-gcc" -c -x assembler-with-cpp -flto $MCU $INC "$f" -o "$OUT/core/$(basename "$f").o"; done
"$AVR_BIN/avr-gcc-ar" rcs "$OUT/core.a" "$OUT"/core/*.o
"$AVR_BIN/avr-g++" $CXXF "$AVR_CORE/libraries/SPI/src/SPI.cpp" -o "$OUT/SPI.o"
# The sketch itself with warnings on and treated as errors, as C++ with Arduino.h
# included first (what the IDE does). The core above is built quietly, like the IDE does.
"$AVR_BIN/avr-g++" $SKF -x c++ -include Arduino.h ../rfid_access/rfid_access.ino -o "$OUT/sketch.o"
"$AVR_BIN/avr-gcc" -Os -flto -fuse-linker-plugin -Wl,--gc-sections -mmcu=atmega328p \
  -o "$OUT/rfid_access.elf" "$OUT/sketch.o" "$OUT/SPI.o" "$OUT/core.a" -lm
"$AVR_BIN/avr-objcopy" -O ihex -R .eeprom "$OUT/rfid_access.elf" "$OUT/rfid_access.hex"
"$AVR_BIN/avr-size" -C --mcu=atmega328p "$OUT/rfid_access.elf"
echo "OK: build/rfid_access.hex written"
