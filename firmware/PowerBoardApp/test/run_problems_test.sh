#!/bin/sh
# Builds and runs the problem log test on the PC, with in-memory flash
# (test/host/ stands in for Arduino, FFat, NVS and the AppLock).
# ARDUINOJSON: ArduinoJson's src folder (default ~/Arduino/libraries/ArduinoJson/src).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
APP=$(dirname "$HERE")
AJ=${ARDUINOJSON:-$HOME/Arduino/libraries/ArduinoJson/src}
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
# problems.cpp includes "app.h" from its own folder first: build a copy
# next to the stand-ins.
cp "$APP/problems.cpp" "$APP/problems.h" "$APP/config.h" "$HERE"/host/*.h "$W/"
# -Wno-maybe-uninitialized: GCC's false alarm inside ArduinoJson's
# iterators, which shows with the sanitizers only.
g++ -std=gnu++17 -Wall -Wextra -Wno-unused-parameter -Wno-maybe-uninitialized -O1 -g \
  -fsanitize=address,undefined -I"$W" -isystem "$AJ" -DARDUINO=10800 \
  -DARDUINOJSON_ENABLE_ARDUINO_STRING=1 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 \
  -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 -DARDUINOJSON_ENABLE_PROGMEM=0 \
  -o "$W/problems_test" "$HERE/problems_test.cpp" "$W/problems.cpp"
"$W/problems_test"
