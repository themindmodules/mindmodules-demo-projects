#!/bin/sh
# Syntax and warning check (needs arm-none-eabi-g++ or any g++). Does not run the tests.
set -e
CXX=${CXX:-arm-none-eabi-g++}
$CXX -std=c++11 -Wall -Wextra -Werror -fsyntax-only -I../fan_controller logic_check.cpp
$CXX -std=c++11 -Wall -Wextra -Werror -fsyntax-only -x c++ -Istubs -I../fan_controller -include Arduino.h ../fan_controller/fan_controller.ino
echo "OK: fan_logic.h, logic_check.cpp and the sketch compile cleanly (tests not executed by this script)"
