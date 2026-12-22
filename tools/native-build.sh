#!/bin/sh
# Build a private lab artifact with a fresh, disposable bearer. No paired files.
set -eu
umask 077
cd "$(dirname "$0")/.."
mkdir -p scratch/native
test ! -e scratch/native/lab.sock || { echo "Shut down the lab VM before rebuilding." >&2; exit 1; }
prefix=${RETRO68:-"$PWD/scratch/retro68-ppc"}
test -r "$prefix/powerpc-apple-macos/cmake/retroppc.toolchain.cmake" || {
    echo "Set RETRO68 to the installed PowerPC toolchain prefix." >&2
    exit 1
}
export HOME="$PWD/scratch/native" TMPDIR="$PWD/scratch"
archive=scratch/yyjson-0.11.1.tar.gz
if ! test -f "$archive"; then
    curl -fsSL https://codeload.github.com/ibireme/yyjson/tar.gz/refs/tags/0.11.1 -o "$archive.tmp"
    mv "$archive.tmp" "$archive"
fi
echo "610a38a5e59192063f5f581ce0c3c1869971c458ea11b58dfe00d1c8269e255d  $archive" | shasum -a 256 -c -
tar -C scratch -xzf "$archive" yyjson-0.11.1/src/yyjson.c yyjson-0.11.1/src/yyjson.h yyjson-0.11.1/LICENSE

openssl rand -hex 32 > scratch/native/token.next
sed 's/.*/#define LAB_TICKET "&"/' scratch/native/token.next > scratch/native/lab_ticket.h
cmake -G Ninja -S native -B scratch/native \
    -DCMAKE_TOOLCHAIN_FILE="$prefix/powerpc-apple-macos/cmake/retroppc.toolchain.cmake" \
    -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY
cmake --build scratch/native
cd scratch/native
dd if=/dev/zero of=lab.next bs=1048576 count=2 2>/dev/null
hformat -l "MCP Trial" lab.next
trap 'humount' EXIT
hcopy -m NativeLab.bin :NativeLab
hls -l :
humount
trap - EXIT
mv lab.next lab.iso
mv token.next lab.token
echo "Lab CD and test ticket are private. Rebuilding invalidates previous client settings."
