#!/bin/sh
# Build a standalone Retro68 toolchain with the open Multiversal interfaces.
set -eu
cd "$(dirname "$0")/.."
umask 077
mkdir -p scratch
cd scratch
rev=a4a389c41e90b1095a40ccf13f28678b6cfbba86
if ! test -e Retro68; then
    git init -q Retro68
    git -C Retro68 fetch --depth 1 https://github.com/autc04/Retro68.git "$rev"
    git -C Retro68 checkout -q FETCH_HEAD
fi
if ! test "$(git -C Retro68 rev-parse HEAD)" = "$rev"; then
    echo "Expected Retro68 revision $rev in scratch/Retro68" >&2
    exit 1
fi
git -C Retro68 submodule update --init --depth 1
if command -v brew >/dev/null; then
    export PATH="$(brew --prefix bison)/bin:$(brew --prefix texinfo)/bin:$PATH"
fi
export CMAKE_POLICY_VERSION_MINIMUM=3.5
export CFLAGS="-O1 -g0" CXXFLAGS="-O0 -g0"
prefix="$PWD/retro68-ppc"
mkdir -p tool-build
cd tool-build
bash ../Retro68/build-toolchain.bash --prefix="$prefix" --no-68k --no-carbon --multiversal --ninja
