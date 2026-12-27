#!/bin/sh
# Tests on a computer (macOS or Linux; needs a C++17 compiler, the SDL2 headers and one firmware build, which downloads LovyanGFX):
#   test/host/run.sh [folder for screenshots]
set -e
cd "$(dirname "$0")/../.."
OUT=${1:-.pio/host}; GFX=${LOVYANGFX:-$(ls -d .pio/libdeps/*/LovyanGFX/src | head -1)}; V=variants/cardputer_adv
mkdir -p "$OUT/o"
FLAGS="-DLGFX_SDL -isystem $GFX -I$V $(sdl2-config --cflags) -O1 -g"
if [ ! -f "$OUT/o/gfx.a" ]; then
  for f in $(find "$GFX/lgfx" \( -name '*.cpp' -o -name '*.c' \) \( -path '*/v1/*.cpp' -o -path '*/utility/*' -o -path '*/Fonts/*' \) | grep -v -E 'platforms/(esp|rp|samd|stm|spre|opencv|frame|ard)'); do
    o="$OUT/o/$(echo "$f" | tr '/. ' '___').o"
    case $f in *.c) cc $FLAGS -w -c "$f" -o "$o" ;; *) c++ -std=c++17 $FLAGS -w -c "$f" -o "$o" ;; esac &
    [ $(jobs -r 2>/dev/null | wc -l) -lt 8 ] || wait
  done; wait
  ar rcs "$OUT/o/gfx.a" "$OUT"/o/*.o
fi
SAN="-fsanitize=address,undefined"
cc -w -c test/host/no_sdl.c -o "$OUT/no_sdl.o"
c++ -std=c++17 -Wall -Wextra $SAN -I$V test/host/core_test.cpp -o "$OUT/core_test" & A=$!
for t in preview app_test web_server; do
  [ -f test/host/$t.cpp ] || continue
  c++ -std=c++17 -Wall $SAN $FLAGS -Itest/host test/host/$t.cpp $V/ui/*.cpp $V/web/*.cpp "$OUT/o/gfx.a" "$OUT/no_sdl.o" -o "$OUT/$t" & B="$B $!"
done
for p in $A $B; do wait $p; done
"$OUT/core_test"
[ ! -f "$OUT/app_test" ] || "$OUT/app_test"
mkdir -p "$OUT/img"; rm -f "$OUT"/img/*.ppm
"$OUT/preview" "$OUT/img"
