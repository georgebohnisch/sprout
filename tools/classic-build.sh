#!/bin/sh
# Build the key-free application. HTTPS identity setup is optional in Preferences.
set -eu
umask 077
cd "$(dirname "$0")/.."
mkdir -p scratch/classic
test ! -e scratch/classic/boot.lock || { echo "Stop the Classic MCP VM first." >&2; exit 1; }
test ! -e scratch/classic/lab.sock || { echo "Stop the Classic MCP VM first." >&2; exit 1; }
prefix=${RETRO68:-"$PWD/../classic-mcp/scratch/retro68-ppc"}
prefix=$(cd "$prefix" && pwd)
tree=${RETRO68_SOURCE:-"$PWD/../classic-mcp/scratch/Retro68"}
test "$(git -C "$tree" rev-parse HEAD)" = a4a389c41e90b1095a40ccf13f28678b6cfbba86
git -C "$tree" diff --exit-code HEAD -- binutils/zlib >/dev/null
export HOME="$PWD/scratch/classic" TMPDIR="$PWD/scratch"
archive=scratch/yyjson-0.11.1.tar.gz
echo "610a38a5e59192063f5f581ce0c3c1869971c458ea11b58dfe00d1c8269e255d  $archive" | shasum -a 256 -c -
tar -C scratch -xzf "$archive" yyjson-0.11.1/src/yyjson.c yyjson-0.11.1/src/yyjson.h yyjson-0.11.1/LICENSE
archive=scratch/mbedtls-4.1.2.tar.bz2
echo "392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126  $archive" | shasum -a 256 -c -
mkdir -p scratch/mbedtls-4.1.2
tar -C scratch/mbedtls-4.1.2 -xjf "$archive" --strip-components 1
archive=${MONO_ARCHIVE:-"$PWD/../classic-mcp/scratch/monocypher-4.0.3.tar.gz"}
echo "40904ada5c7ee4f7741733e38b69a30a4b0561cbffba5ffe7c2dce16136d540251ec0d9056ff606510d3b5b708fb8a40db7e0870d4a0b2dc17ba2bfb880f8965  $archive" | shasum -a 512 -c -
tar -C scratch/classic -xzf "$archive" monocypher-4.0.3/src/monocypher.c monocypher-4.0.3/src/monocypher.h monocypher-4.0.3/LICENCE.md
cmake -DCLASSIC_MCP=ON -G Ninja -S native/secure -B scratch/classic -DZLIB_SOURCE="$tree/binutils/zlib" \
 -DCMAKE_TOOLCHAIN_FILE="$prefix/powerpc-apple-macos/cmake/retroppc.toolchain.cmake" \
 -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY
cmake --build scratch/classic --target ClassicMCP_APPL -j6
test -s scratch/classic/ClassicMCP.APPL && test -s scratch/classic/ClassicMCP.bin
py=${ICON_PYTHON:-python3}
"$py" -IB tools/classic-icons.py > scratch/classic/icons.r
# Retro68 uses an unspaced CMake identifier. Rez uses the output basename
# for the actual Finder name and calculates the MacBinary header CRC.
(
    cd scratch/classic
    "$prefix/bin/Rez" "$prefix/powerpc-apple-macos/RIncludes/RetroPPCAPPL.r" \
        -I"$prefix/powerpc-apple-macos/RIncludes" '-DCFRAG_NAME="Classic MCP"' \
        -o 'Classic MCP.bin' --cc 'Classic MCP.dsk' -t APPL -c McPk --data ClassicMCP.pef \
        confirm.r.rsrc.bin secure.r.rsrc.bin icons.r
    mv 'Classic MCP.bin' ClassicMCP.bin
    mv 'Classic MCP.dsk' ClassicMCP.dsk
)
"$py" -IB tools/classic-icons.py --mark-bundle
# The PEM writer contains the literal BEGIN markers. Reject encoded key material.
if LC_ALL=C perl -0777 -ne 'exit(/BEGIN (?:EC )?PRIVATE KEY-----\r?\n[A-Za-z0-9+\/]{48}/ ? 0 : 1)' scratch/classic/ClassicMCP.APPL ||
    LC_ALL=C grep -aEq 'lab_ticket|Bearer [a-zA-Z0-9_-]{32}|Pairing code.txt|native-os9-lab|Offline tests only|Run Keys:Private' scratch/classic/ClassicMCP.APPL; then
    echo "Unexpected lab or pairing code" >&2; exit 1
fi
