#!/bin/sh
# The application disc is key-free. Provision a new identity at each cold boot.
set -eu
umask 077
cd "$(dirname "$0")/.."
mkdir -p scratch/secure
test ! -e scratch/secure/lab.sock || { echo "Stop the TLS VM first." >&2; exit 1; }
. tools/native-deps.sh
export HOME="$PWD/scratch/secure" TMPDIR="$PWD/scratch"
prepare_kit
prepare_mbedtls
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
