#!/bin/sh
# Run only the cloned, self-contained disk in this checkout. No host file share,
# bridge, secondary adapter or public socket. Writable blocks stay in scratch.
set -eu
umask 077
cd "$(dirname "$0")/../scratch"
export TMPDIR="$PWD"
test -f os9.qcow2 && test ! -L os9.qcow2 && test ! -w os9.qcow2 || {
    echo 'Provide a read-only, standalone scratch/os9.qcow2 clone.' >&2; exit 1
}
qemu-img info --output=json os9.qcow2 | jq -e '
  .format=="qcow2" and (has("backing-filename")|not) and
  (."format-specific".data|has("data-file")|not)
' >/dev/null
test -f bench/bench.iso
test ! -e bench/lab.sock || { echo "QMP socket in use" >&2; exit 1; }
exec qemu-system-ppc -name ToolBench -M mac99,via=pmu -m 96 \
    -boot c -rtc base=localtime -snapshot \
    -drive file=os9.qcow2,format=qcow2,media=disk \
    -drive file=bench/bench.iso,format=raw,id=cd,if=ide,index=2,media=cdrom,readonly=on \
    -g 1024x768x32 -prom-env 'vga-ndrv?=true' -prom-env 'auto-boot?=true' \
    -nic none -qmp unix:bench/lab.sock,server=on,wait=off \
    -monitor none -serial none -parallel none -display "${QEMU_DISPLAY:-none}" \
    -pidfile bench/lab.pid
