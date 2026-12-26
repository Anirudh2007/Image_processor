#!/bin/sh
# Builds docs/image_tool.js and docs/image_tool.wasm with Emscripten.
# The files in docs/ were built with emcc 7.0.5, libpng 1.6.59, libjpeg 9f.
# Set up Emscripten first: https://emscripten.org/docs/getting_started/
set -e
cd "$(dirname "$0")/.."

# ABORTING_MALLOC=0: malloc returns NULL when memory runs out, so the C code
#   can give an error message.
# DYNAMIC_EXECUTION=0: no eval, so the page works under a strict security policy.
emcc -O3 -std=c11 -Wall -Wextra -Iinclude \
  -DHAVE_LIBPNG -DHAVE_LIBJPEG -sUSE_LIBPNG=1 -sUSE_LIBJPEG=1 \
  src/image.c src/exif.c src/filters.c src/driver_registry.c src/drivers/*.c \
  web/wasm_api.c -o docs/image_tool.js \
  -sMODULARIZE=1 -sEXPORT_NAME=createImageTool -sENVIRONMENT=web,worker,node \
  -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=2GB -sABORTING_MALLOC=0 \
  -sDYNAMIC_EXECUTION=0 -sFILESYSTEM=1 \
  -sEXPORTED_RUNTIME_METHODS=ccall,UTF8ToString,FS,HEAPU8,HEAPU32
cp THIRD-PARTY.md docs/THIRD-PARTY.txt
ls -l docs/image_tool.js docs/image_tool.wasm
