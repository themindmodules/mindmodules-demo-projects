#!/bin/sh
# Compile checks for the metronome firmware. Needs arm-none-eabi-g++ or any g++.
#  1. metronome_logic.h as C++11, the language level the Arduino AVR core uses.
#  2. logic_check.cpp as C++14: every test is a static_assert, so the compiler runs
#     them and this step only passes if all of them pass.
#  3. metronome.ino as C++11 against the stub headers in stubs/ (catches typos and
#     type errors in the sketch; the real Arduino core is not used here).
set -e
CXX=${CXX:-arm-none-eabi-g++}
FLAGS="-Wall -Wextra -Werror -fsyntax-only"
$CXX -std=gnu++11 $FLAGS -I../metronome -x c++ ../metronome/metronome_logic.h
echo "OK: metronome_logic.h compiles as C++11"
$CXX -std=c++14 $FLAGS -I../metronome logic_check.cpp
echo "OK: logic_check.cpp compiles as C++14, all 59 static_assert checks passed"
$CXX -std=gnu++11 $FLAGS -Istubs -I../metronome -include Arduino.h -x c++ ../metronome/metronome.ino
echo "OK: metronome.ino compiles against the stub headers"
