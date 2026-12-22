#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
prefix=${RETRO68:-"$PWD/scratch/retro68-ppc"}
mkdir -p scratch
archive=scratch/monocypher-4.0.3.tar.gz
if ! test -f "$archive"; then
    curl -fLSs https://monocypher.org/download/monocypher-4.0.3.tar.gz -o "$archive.tmp"
    mv "$archive.tmp" "$archive"
fi
echo "40904ada5c7ee4f7741733e38b69a30a4b0561cbffba5ffe7c2dce16136d540251ec0d9056ff606510d3b5b708fb8a40db7e0870d4a0b2dc17ba2bfb880f8965  $archive" | shasum -a 512 -c -
if ! test -f scratch/monocypher-4.0.3/src/monocypher.c; then
    tar -C scratch -xzf "$archive"
fi
cmake -G Ninja -S guest -B scratch/build \
    -DCMAKE_TOOLCHAIN_FILE="$prefix/powerpc-apple-macos/cmake/retroppc.toolchain.cmake" \
    -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY
cmake --build scratch/build
