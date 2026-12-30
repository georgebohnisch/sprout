#!/bin/sh
# Build the standalone PowerPC application.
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
jent=e783cf1c450bce4d72f95c9f9c84546a6094976a
echo "bcbb2750d2f57c9bc8659a5dc4972f883ceb0a2b7504ba7a43b642ac34843278  scratch/jitterentropy-3.7.0.tar.gz" | shasum -a 256 -c -
mkdir -p scratch/jitterentropy
tar -C scratch/jitterentropy -xzf scratch/jitterentropy-3.7.0.tar.gz --strip-components 1 \
    "jitterentropy-library-$jent/src" "jitterentropy-library-$jent/jitterentropy.h" \
    "jitterentropy-library-$jent/arch/jitterentropy-base-power.h" "jitterentropy-library-$jent/LICENSE"
# Use the upstream PowerPC time base. Classic Mac OS has no POSIX scheduling
# and the optional threaded timer is disabled.
sed -e 's|#include <sched.h>|#include <sys/types.h>|' -e '/sched_yield();/d' \
    scratch/jitterentropy/arch/jitterentropy-base-power.h > scratch/jitterentropy/jitterentropy-base-user.h
cn=aed0d5076f4eb024118f96b4fc8ff5652c5b83e5
echo "7b63bfa5177cc166013ea521aecbf9dcaefa1661a063e40dc6d75ea4e694feaa  scratch/classicnet.tar.gz" | shasum -a 256 -c -
mkdir -p scratch/classicnet
tar -C scratch/classicnet -xzf scratch/classicnet.tar.gz --strip-components 1 \
    "ClassicNet-$cn/include/classicnet" "ClassicNet-$cn/src/cn_http.c" "ClassicNet-$cn/src/cn_request.c" \
    "ClassicNet-$cn/src/cn_ascii.h" "ClassicNet-$cn/LICENSE" "ClassicNet-$cn/NOTICE"
echo "96bcec06264976f37460779acf28c5a7cfe8a3c0aae11a8ffcee05c0bddf08c6  native/classic/isrg-root-x1.der" | shasum -a 256 -c -
echo "69729b8e15a86efc177a57afb7171dfc64add28c2fca8cf1507e34453ccb1470  native/classic/isrg-root-x2.der" | shasum -a 256 -c -
xxd -i < native/classic/isrg-root-x1.der > scratch/classic/asset_root.inc
xxd -i < native/classic/isrg-root-x2.der > scratch/classic/github_root.inc
archive=${MONO_ARCHIVE:-"$PWD/../classic-mcp/scratch/monocypher-4.0.3.tar.gz"}
echo "40904ada5c7ee4f7741733e38b69a30a4b0561cbffba5ffe7c2dce16136d540251ec0d9056ff606510d3b5b708fb8a40db7e0870d4a0b2dc17ba2bfb880f8965  $archive" | shasum -a 512 -c -
tar -C scratch/classic -xzf "$archive" monocypher-4.0.3/src/monocypher.c monocypher-4.0.3/src/monocypher.h monocypher-4.0.3/LICENCE.md
cmake -DCLASSIC_MCP=ON -DSPROUT_UPDATE_LAB="${SPROUT_UPDATE_LAB:-OFF}" -G Ninja -S native/secure -B scratch/classic -DZLIB_SOURCE="$tree/binutils/zlib" \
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
