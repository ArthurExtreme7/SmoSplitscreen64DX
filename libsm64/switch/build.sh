#!/bin/sh
# switch/build.sh: libsm64 as a static library for the Switch NRO (devkitA64) -> switch/libsm64.a
set -e
cd "$(dirname "$0")/.."
CC=/opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc
AR=/opt/devkitpro/devkitA64/bin/aarch64-none-elf-ar
[ -f src/decomp/mario/geo.inc.c ] || make src/decomp/mario/geo.inc.c
O=switch/obj; mkdir -p $O
FLAGS="-O2 -g -fno-strict-aliasing -ffunction-sections -fdata-sections -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
 -D__SWITCH__ -DGBI_FLOATS -DVERSION_US -DNO_SEGMENTED_MEMORY -w -Isrc/decomp/include -Isrc"
objs=""
for f in $(ls src/*.c src/decomp/*.c src/decomp/engine/*.c src/decomp/include/PR/*.c src/decomp/game/*.c src/decomp/pc/*.c \
           src/decomp/pc/audio/*.c src/decomp/mario/*.c src/decomp/tools/*.c src/decomp/audio/*.c 2>/dev/null); do
  o=$O/$(echo $f | tr / _ | sed 's/\.c$/.o/')
  [ $o -nt $f ] || $CC $FLAGS -c $f -o $o &
  objs="$objs $o"
  [ $(jobs -r | wc -l) -ge 8 ] && wait -n 2>/dev/null || true
done
wait
rm -f switch/libsm64.a; $AR rcs switch/libsm64.a $objs
echo "built switch/libsm64.a ($(echo $objs | wc -w) objects)"
