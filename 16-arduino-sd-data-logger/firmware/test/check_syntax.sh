#!/bin/sh
# Compile checks for the SD logger firmware. Needs arm-none-eabi-g++ or any g++.
#  1. sdlog_logic.h as C++11, the language level the Arduino AVR core uses.
#  2. logic_check.cpp as C++14: every test is a static_assert, so the compiler runs
#     them and this step only passes if all of them pass.
#  3. sd_logger.ino as C++11 against the stub headers in stubs/ (catches typos and
#     type errors in the sketch; the real Arduino libraries are not used here).
set -e
CXX=${CXX:-arm-none-eabi-g++}
FLAGS="-Wall -Wextra -Werror -fsyntax-only"
$CXX -std=gnu++11 $FLAGS -I../sd_logger -x c++ ../sd_logger/sdlog_logic.h
echo "OK: sdlog_logic.h compiles as C++11"
$CXX -std=c++14 $FLAGS -I../sd_logger logic_check.cpp
echo "OK: logic_check.cpp compiles as C++14, all 21 static_assert checks passed"
$CXX -std=gnu++11 $FLAGS -Istubs -I../sd_logger -include Arduino.h -x c++ ../sd_logger/sd_logger.ino
echo "OK: sd_logger.ino compiles against the stub headers"
