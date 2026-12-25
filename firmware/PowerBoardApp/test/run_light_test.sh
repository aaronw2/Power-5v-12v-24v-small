#!/bin/sh
# Builds and runs the colour and ambient light test on the PC. The code
# under test is cut out of app.cpp (from "Colour and light" to
# appLightText(), and mix()), so the test always sees the current code.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
APP=$(dirname "$HERE")
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
awk '/^\/\/ ---- Colour and light/{p=1} /^String appLightText/{p=0} p' \
  "$APP/app.cpp" > "$W/light_block.inc"
awk '/^static uint32_t mix\(uint32_t a, uint32_t b, float k\)/{p=1} p{print}
     p&&/^}/{exit}' "$APP/app.cpp" > "$W/light_mix.inc"
cp "$APP/config.h" "$W/"
g++ -std=c++17 -Wall -Wextra -Wno-unused-variable -fsanitize=address,undefined \
  -I"$W" -o "$W/light_test" "$HERE/light_test.cpp"
"$W/light_test"
