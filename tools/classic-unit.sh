#!/bin/sh
# No provisioning material is used by the server-authenticated build tests.
set -eu
cd "$(dirname "$0")/.."
umask 077
tools/secure-unit.sh --classic
mkdir -p scratch/secure/stubs
printf '%s\n' 'enum { memFullErr = -108 };' 'unsigned long TickCount(void);' > scratch/secure/stubs/Multiverse.h
# Dead-strip unused receive/send routines. This fixture has no socket support.
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-unused-parameter -DKIT_HTTPS -DCLASSIC_MCP \
   -Iscratch/secure/stubs -Inative/kit -Iscratch/yyjson-0.11.1/src \
   -Wl,-dead_strip tests/classic_bind.c -o scratch/secure/classic-bind
scratch/secure/classic-bind
cc -std=gnu11 -O1 -g -Wall -Wextra -Werror -fno-omit-frame-pointer -fsanitize=address,undefined \
   -Inative/classic -Inative/kit tests/classic_resource_map.c native/classic/resource_map.c \
   -o scratch/secure/classic-resources
UBSAN_OPTIONS=halt_on_error=1 scratch/secure/classic-resources
