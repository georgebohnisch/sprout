# Sourced from the repository root by the PowerPC build scripts.
# Always verify the pinned inputs, including when rebuilding incrementally.
prepare_yyjson() {
    archive=scratch/yyjson-0.11.1.tar.gz
    echo "610a38a5e59192063f5f581ce0c3c1869971c458ea11b58dfe00d1c8269e255d  $archive" | shasum -a 256 -c -
    tar -C scratch -xzf "$archive" yyjson-0.11.1/src/yyjson.c yyjson-0.11.1/src/yyjson.h yyjson-0.11.1/LICENSE
}

prepare_mbedtls() {
    archive=scratch/mbedtls-4.1.2.tar.bz2
    echo "392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126  $archive" | shasum -a 256 -c -
    mkdir -p scratch/mbedtls-4.1.2
    tar -C scratch/mbedtls-4.1.2 -xjf "$archive" --strip-components 1
}

prepare_kit() {
    prefix=${RETRO68:-"$PWD/../classic-mcp/scratch/retro68-ppc"}
    prefix=$(cd "$prefix" && pwd)
    tree=${RETRO68_SOURCE:-"$PWD/../classic-mcp/scratch/Retro68"}
    tree=$(cd "$tree" && pwd)
    test "$(git -C "$tree" rev-parse HEAD)" = a4a389c41e90b1095a40ccf13f28678b6cfbba86
    git -C "$tree" diff --exit-code HEAD -- binutils/zlib >/dev/null
    prepare_yyjson
}
