#!/bin/sh
# Host-side portable codec, validation and dispatch tests. The guest has no
# test runtime dependencies. Use the previously verified SDK only as a reader.
set -eu
cd "$(dirname "$0")/.."
umask 077
mkdir -p scratch/bench
yy=scratch/yyjson-0.11.1/src
cc -std=gnu11 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
 -Wall -Wextra -Werror -DKIT_OFFLINE -I"$yy" -Inative/kit \
 native/kit/schema.c native/kit/text.c native/kit/binary.c native/kit/png.c \
 "$yy/yyjson.c" tests/kit_unit.c -lz -o scratch/bench/kit-unit
UBSAN_OPTIONS=halt_on_error=1 scratch/bench/kit-unit > scratch/bench/vectors.jsonl
"${TEST_PYTHON:-../classic-mcp/.venv/bin/python}" -IB tests/kit_vectors.py scratch/bench/vectors.jsonl
