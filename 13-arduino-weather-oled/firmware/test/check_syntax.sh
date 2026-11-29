#!/bin/sh
# Compile checks for the weather station firmware. Needs arm-none-eabi-g++ or any g++.
#  1. weather_logic.h as C++11, the language level the Arduino AVR core uses.
#  2. logic_check.cpp as C++14: every test is a static_assert, so the compiler runs
#     them and this step only passes if all of them pass.
#  3. weather_oled.ino as C++11 against the stub headers in stubs/ (catches typos and
#     type errors in the sketch; the real Arduino libraries are not used here).
set -e
CXX=${CXX:-arm-none-eabi-g++}
FLAGS="-Wall -Wextra -Werror -fsyntax-only"
$CXX -std=gnu++11 $FLAGS -I../weather_oled -x c++ ../weather_oled/weather_logic.h
echo "OK: weather_logic.h compiles as C++11"
$CXX -std=c++14 $FLAGS -I../weather_oled logic_check.cpp
echo "OK: logic_check.cpp compiles as C++14, all 16 static_assert checks passed"
$CXX -std=gnu++11 $FLAGS -Istubs -I../weather_oled -include Arduino.h -x c++ ../weather_oled/weather_oled.ino
echo "OK: weather_oled.ino compiles against the stub headers"
