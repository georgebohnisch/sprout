#!/bin/sh
# Build the key-free application. HTTPS identity setup is optional in Preferences.
set -eu
umask 077
cd "$(dirname "$0")/.."
mkdir -p scratch/pink
test ! -e scratch/pink/boot.lock || { echo "Stop the PinkMCP VM first." >&2; exit 1; }
test ! -e scratch/pink/lab.sock || { echo "Stop the PinkMCP VM first." >&2; exit 1; }
prefix=${RETRO68:-"$PWD/../classic-mcp/scratch/retro68-ppc"}
tree=${RETRO68_SOURCE:-"$PWD/../classic-mcp/scratch/Retro68"}
test "$(git -C "$tree" rev-parse HEAD)" = a4a389c41e90b1095a40ccf13f28678b6cfbba86
git -C "$tree" diff --exit-code HEAD -- binutils/zlib >/dev/null
export HOME="$PWD/scratch/pink" TMPDIR="$PWD/scratch"
archive=scratch/yyjson-0.11.1.tar.gz
echo "610a38a5e59192063f5f581ce0c3c1869971c458ea11b58dfe00d1c8269e255d  $archive" | shasum -a 256 -c -
tar -C scratch -xzf "$archive" yyjson-0.11.1/src/yyjson.c yyjson-0.11.1/src/yyjson.h yyjson-0.11.1/LICENSE
archive=scratch/mbedtls-4.1.2.tar.bz2
echo "392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126  $archive" | shasum -a 256 -c -
mkdir -p scratch/mbedtls-4.1.2
tar -C scratch/mbedtls-4.1.2 -xjf "$archive" --strip-components 1
archive=${MONO_ARCHIVE:-"$PWD/../classic-mcp/scratch/monocypher-4.0.3.tar.gz"}
echo "40904ada5c7ee4f7741733e38b69a30a4b0561cbffba5ffe7c2dce16136d540251ec0d9056ff606510d3b5b708fb8a40db7e0870d4a0b2dc17ba2bfb880f8965  $archive" | shasum -a 512 -c -
tar -C scratch/pink -xzf "$archive" monocypher-4.0.3/src/monocypher.c monocypher-4.0.3/src/monocypher.h monocypher-4.0.3/LICENCE.md
cmake -DPINK_MAC=ON -G Ninja -S native/secure -B scratch/pink -DZLIB_SOURCE="$tree/binutils/zlib" \
 -DCMAKE_TOOLCHAIN_FILE="$prefix/powerpc-apple-macos/cmake/retroppc.toolchain.cmake" \
 -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY
cmake --build scratch/pink --target PinkMCP_APPL -j6
test -s scratch/pink/PinkMCP.APPL && test -s scratch/pink/PinkMCP.bin
# The PEM writer contains the literal BEGIN markers. Reject encoded key material.
if LC_ALL=C perl -0777 -ne 'exit(/BEGIN (?:EC )?PRIVATE KEY-----\r?\n[A-Za-z0-9+\/]{48}/ ? 0 : 1)' scratch/pink/PinkMCP.APPL ||
    LC_ALL=C grep -aEq 'lab_ticket|Bearer [a-zA-Z0-9_-]{32}|Pairing code.txt|native-os9-lab|Offline tests only|Run Keys:Private' scratch/pink/PinkMCP.APPL; then
    echo "Unexpected lab or pairing code" >&2; exit 1
fi
