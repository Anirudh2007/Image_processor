#!/bin/sh
# Runs tests/tests.c as WebAssembly in Node. size_t is 32 bits there, so this
# is where a width * height * channels overflow would show.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
emcc -O1 -std=c11 -Iinclude -DHAVE_LIBPNG -DHAVE_LIBJPEG \
  -sUSE_LIBPNG=1 -sUSE_LIBJPEG=1 -sALLOW_MEMORY_GROWTH=1 -sSAFE_HEAP=1 \
  tests/tests.c src/image.c src/exif.c src/filters.c src/driver_registry.c \
  src/drivers/*.c -o build/tests32.js
node build/tests32.js .
