#!/bin/sh
set -eu
umask 077
cd "$(dirname "$0")/.."
mono=scratch/pink/monocypher-4.0.3/src
cc -std=c11 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
 -Wall -Wextra -Werror -Inative/pink -I"$mono" \
 native/pink/bundle.c "$mono/monocypher.c" tests/pink_unit.c -o scratch/pink/pink-unit
cd scratch/pink
run=$(cat live)
printf '%s\n' "$run" | grep -Eq '^run-[A-Za-z0-9]{8}$'
cd "$run"
test "$(cat enrollment)" = 'Disposable QEMU'
UBSAN_OPTIONS=halt_on_error=1 ../pink-unit
