#!/bin/sh
# The application disc is key-free. Provision a new identity at each cold boot.
set -eu
umask 077
cd "$(dirname "$0")/.."
mkdir -p scratch/secure
test ! -e scratch/secure/lab.sock || { echo "Stop the TLS VM first." >&2; exit 1; }
prefix=${RETRO68:-"$PWD/../classic-mcp/scratch/retro68-ppc"}
tree=${RETRO68_SOURCE:-"$PWD/../classic-mcp/scratch/Retro68"}
test "$(git -C "$tree" rev-parse HEAD)" = a4a389c41e90b1095a40ccf13f28678b6cfbba86
git -C "$tree" diff --exit-code HEAD -- binutils/zlib >/dev/null
export HOME="$PWD/scratch/secure" TMPDIR="$PWD/scratch"
archive=scratch/yyjson-0.11.1.tar.gz
echo "610a38a5e59192063f5f581ce0c3c1869971c458ea11b58dfe00d1c8269e255d  $archive" | shasum -a 256 -c -
tar -C scratch -xzf "$archive" yyjson-0.11.1/src/yyjson.c yyjson-0.11.1/src/yyjson.h yyjson-0.11.1/LICENSE
archive=scratch/mbedtls-4.1.2.tar.bz2
echo "392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126  $archive" | shasum -a 256 -c -
mkdir -p scratch/mbedtls-4.1.2
tar -C scratch/mbedtls-4.1.2 -xjf "$archive" --strip-components 1
cmake -G Ninja -S native/secure -B scratch/secure -DZLIB_SOURCE="$tree/binutils/zlib" \
 -DCMAKE_TOOLCHAIN_FILE="$prefix/powerpc-apple-macos/cmake/retroppc.toolchain.cmake" \
 -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY
cmake --build scratch/secure
cd scratch/secure
# Keep the original paired agent and offline test entry points out.
if LC_ALL=C grep -aEq 'lab_ticket|Bearer |Pairing code.txt|native-os9-lab|Offline tests only' SecureMac.APPL; then
    echo "Unexpected lab or pairing code" >&2; exit 1
fi
dd if=/dev/zero of=secure.next bs=1048576 count=2 2>/dev/null
hformat -l "MCP TLS" secure.next
trap 'humount' EXIT
hcopy -m SecureMac.bin :SecureMac
hcopy -m ToolTarget.bin :ToolTarget
hls -l :
humount
trap - EXIT
mv secure.next secure.iso
