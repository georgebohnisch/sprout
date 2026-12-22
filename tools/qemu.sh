#!/bin/sh
# Use only the standalone copy in scratch. Even this copy stays read-only.
set -eu
cd "$(dirname "$0")/../scratch"
umask 077
export TMPDIR="$PWD"
disk=${QEMU_DISK:-os9.qcow2}
case "$disk" in
    */*|*,*|.*) echo "Use one local filename under scratch" >&2; exit 1;;
esac
test -f "$disk"
test ! -L "$disk"
qemu-img info --output json "$disk" | python3 -c 'import json,sys
info = json.load(sys.stdin)
if info["format"] != "qcow2" or "backing-filename" in info:
    sys.exit("Supply an independent qcow2 copy in scratch")'
cdrom=id=cd,if=ide,index=2,media=cdrom,readonly=on
if [ "$#" -gt 0 ]; then
    image=$(python3 -c 'import sys
from pathlib import Path
p = Path(sys.argv[1]).resolve(strict=True).relative_to(Path.cwd())
if not p.is_file() or p.suffix != ".iso" or "," in str(p):
    sys.exit("Expected an ISO file under scratch")
print(p)' "$1")
    cdrom="$cdrom,file=$image,format=raw"
fi
exec qemu-system-ppc -name 'Classic MCP test' -M mac99,via=pmu -m "${QEMU_RAM_MB:-96}" \
  -rtc base=localtime -boot c -snapshot \
  -drive "file=$disk,format=qcow2,media=disk" \
  -drive "$cdrom" \
  -g 1024x768x32 -prom-env 'vga-ndrv?=true' -prom-env 'auto-boot?=true' \
  -netdev user,id=net0,restrict=on,hostfwd=tcp:127.0.0.1:19850-:19849 \
  -device sungem,netdev=net0 -qmp unix:qmp.sock,server=on,wait=off \
  -display "${QEMU_DISPLAY:-none}" -pidfile qemu.pid
