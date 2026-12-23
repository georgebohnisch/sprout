#!/bin/sh
# Only the network-free, fixed OS 9 self-test. No tickets or pairing files.
set -eu
umask 077
cd "$(dirname "$0")/.."
mkdir -p scratch/bench
test ! -e scratch/bench/lab.sock || { echo "Stop the offline VM first." >&2; exit 1; }
prefix=${RETRO68:-"$PWD/../classic-mcp/scratch/retro68-ppc"}
tree=${RETRO68_SOURCE:-"$PWD/../classic-mcp/scratch/Retro68"}
test "$(git -C "$tree" rev-parse HEAD)" = a4a389c41e90b1095a40ccf13f28678b6cfbba86
git -C "$tree" diff --exit-code HEAD -- binutils/zlib >/dev/null
export HOME="$PWD/scratch/bench" TMPDIR="$PWD/scratch"
archive=scratch/yyjson-0.11.1.tar.gz
echo "610a38a5e59192063f5f581ce0c3c1869971c458ea11b58dfe00d1c8269e255d  $archive" | shasum -a 256 -c -
tar -C scratch -xzf "$archive" yyjson-0.11.1/src/yyjson.c yyjson-0.11.1/src/yyjson.h yyjson-0.11.1/LICENSE
cmake -G Ninja -S native/bench -B scratch/bench -DZLIB_SOURCE="$tree/binutils/zlib" \
 -DCMAKE_TOOLCHAIN_FILE="$prefix/powerpc-apple-macos/cmake/retroppc.toolchain.cmake" \
 -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY
cmake --build scratch/bench
cd scratch/bench
for app in ToolBench ToolTarget; do
    if LC_ALL=C grep -aEq 'OpenTransportLib|OpenTptInternetLib|OTBind|OTListen' "$app.APPL"; then
        echo "Unexpected networking in $app" >&2; exit 1
    fi
done
dd if=/dev/zero of=bench.next bs=1048576 count=2 2>/dev/null
hformat -l "MCP Tools" bench.next
trap 'humount' EXIT
hcopy -m ToolBench.bin :ToolBench
hcopy -m ToolTarget.bin :ToolTarget
hls -l :
humount
trap - EXIT
mv bench.next bench.iso
