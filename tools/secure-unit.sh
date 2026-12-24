#!/bin/sh
set -eu
umask 077
cd "$(dirname "$0")/.."
mkdir -p scratch/secure
yy=scratch/yyjson-0.11.1/src
check_variant() {
    name=$1
    shift
    cc -std=gnu11 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
     -Wall -Wextra -Werror -DKIT_HTTPS -I"$yy" -Inative/kit -Inative/secure \
     native/http.c native/rpc.c native/kit/schema.c native/kit/text.c native/kit/binary.c \
     "$yy/yyjson.c" tests/secure_unit.c "$@" -o "scratch/secure/$name"
    UBSAN_OPTIONS=halt_on_error=1 "scratch/secure/$name"
}
case "${1:-}" in
    ""|--classic) ;;
    *) echo "Usage: tools/secure-unit.sh [--classic]" >&2; exit 2 ;;
esac
check_variant secure-unit
# SecureMac alone has no Monocypher dependency. The Classic MCP test entry
# point runs both variants after the Classic MCP build unpacks that library.
test "${1:-}" = --classic || exit 0
mono=scratch/classic/monocypher-4.0.3/src
check_variant classic-activity-unit -DCLASSIC_MCP -Itests/volume native/classic/inventory.c \
    native/classic/terminology.c native/classic/network.c native/classic/volume.c -Inative/classic -I"$mono" native/classic/activity.c \
    -DLOG_FILE_MAX=60000 native/classic/journal.c tests/journal_io.c native/classic/auth.c "$mono/monocypher.c"
