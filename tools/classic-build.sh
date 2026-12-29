#!/bin/sh
# Build the key-free application. HTTPS identity setup is optional in Preferences.
set -eu
umask 077
cd "$(dirname "$0")/.."
mkdir -p scratch/classic
test ! -e scratch/classic/boot.lock || { echo "Stop the Sprout VM first." >&2; exit 1; }
test ! -e scratch/classic/lab.sock || { echo "Stop the Sprout VM first." >&2; exit 1; }
. tools/native-deps.sh
export HOME="$PWD/scratch/classic" TMPDIR="$PWD/scratch"
prepare_kit
prepare_mbedtls
archive=${MONO_ARCHIVE:-"$PWD/../classic-mcp/scratch/monocypher-4.0.3.tar.gz"}
echo "40904ada5c7ee4f7741733e38b69a30a4b0561cbffba5ffe7c2dce16136d540251ec0d9056ff606510d3b5b708fb8a40db7e0870d4a0b2dc17ba2bfb880f8965  $archive" | shasum -a 512 -c -
tar -C scratch/classic -xzf "$archive" monocypher-4.0.3/src/monocypher.c monocypher-4.0.3/src/monocypher.h monocypher-4.0.3/LICENCE.md
cmake -DCLASSIC_MCP=ON -G Ninja -S native/secure -B scratch/classic -DZLIB_SOURCE="$tree/binutils/zlib" \
 -DCMAKE_TOOLCHAIN_FILE="$prefix/powerpc-apple-macos/cmake/retroppc.toolchain.cmake" \
 -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY
cmake --build scratch/classic --target Sprout_APPL -j6
test -s scratch/classic/Sprout.APPL && test -s scratch/classic/Sprout.bin
py=${ICON_PYTHON:-python3}
"$py" -IB tools/classic-icons.py > scratch/classic/icons.r
# Repack with the Finder icon family. Rez uses the basename for the MacBinary header.
(
    cd scratch/classic
    "$prefix/bin/Rez" "$prefix/powerpc-apple-macos/RIncludes/RetroPPCAPPL.r" \
        -I"$prefix/powerpc-apple-macos/RIncludes" '-DCFRAG_NAME="Sprout"' \
        -o 'Sprout.bin' --cc 'Sprout.dsk' -t APPL -c McPk --data Sprout.pef \
        confirm.r.rsrc.bin secure.r.rsrc.bin icons.r
)
"$py" -IB tools/classic-icons.py --mark-bundle
# The PEM writer contains the literal BEGIN markers. Reject encoded key material.
if LC_ALL=C perl -0777 -ne 'exit(/BEGIN (?:EC )?PRIVATE KEY-----\r?\n[A-Za-z0-9+\/]{48}/ ? 0 : 1)' scratch/classic/Sprout.APPL ||
    LC_ALL=C grep -aEq 'lab_ticket|Bearer [a-zA-Z0-9_-]{32}|Pairing code.txt|native-os9-lab|Offline tests only|Run Keys:Private' scratch/classic/Sprout.APPL; then
    echo "Unexpected lab or pairing code" >&2; exit 1
fi
