#!/bin/sh
# Re-records src/spelling.pcm. $1: the lib/picotts folder of a lora-aprs-pager checkout. $2: a work folder for the build.
set -e
cd "$(dirname "$0")/.."
P=${1:?path to lora-aprs-pager/lib/picotts}; W=${2:?work folder}; mkdir -p "$W/obj" "$W/shim"
[ "$(uname)" = Darwin ] && printf '#include <machine/endian.h>\n#define __BYTE_ORDER __BYTE_ORDER__\n#define __LITTLE_ENDIAN __ORDER_LITTLE_ENDIAN__\n#define __BIG_ENDIAN __ORDER_BIG_ENDIAN__\n' > "$W/shim/endian.h"
for f in "$P"/src/*.c; do cc -O2 -w -I"$W/shim" -I"$P/src" -c "$f" -o "$W/obj/$(basename "$f" .c).o"; done
c++ -std=c++17 -I"$W/shim" -I"$P/src" tools/make_spelling.cpp "$W"/obj/*.o -lm -o "$W/make_spelling"
"$W/make_spelling" "$P/lang" src
