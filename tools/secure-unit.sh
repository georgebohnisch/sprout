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
check_variant secure-unit
check_variant pink-activity-unit -DPINK_MAC native/pink/activity.c
