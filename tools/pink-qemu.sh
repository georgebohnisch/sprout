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

export HOME="$PWD/pink"
test -f pink/PinkMCP.bin
test ! -e pink/lab.sock && test ! -e pink/live || { echo 'Check existing lab first' >&2; exit 1; }
case "${1:-2}" in
    2|3) subnets=${1:-2} ;;
    move) export PINK_MOVE_TEST=1; subnets="2 3" ;;
    *) exit 2 ;;
esac
mkdir pink/boot.lock
run=$(mktemp -d "$PWD/pink/run-XXXXXXXX")
cleanup() {
    rm -f pink/live "$run"/*.key "$run"/*.crt "$run"/*.csr "$run"/*.ext \
        "$run"/enrollment "$run"/.hcwd "$run"/route "$run"/"Unlock Code.txt" \
        "$run"/"MCP Identity" "$run"/"Next Identity" "$run"/app.iso
    rmdir "$run" pink/boot.lock
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
basename "$run" > pink/live
node ../tools/pink-issue.mjs lab
identity="MCP Identity"
for subnet in $subnets; do
    echo "Restricted QEMU boot on 10.0.$subnet.0/24"
    (
        export HOME="$run"
        dd if=/dev/zero of="$run/app.iso" bs=1048576 count=2 2>/dev/null
        hformat -l 'MCP TLS' "$run/app.iso"
        trap humount EXIT
        hcopy -m pink/PinkMCP.bin :PinkMCP
        hcopy -r "$run/$identity" ':MCP Identity'
        hls -l :
    )
    qemu-system-ppc -name PinkMCP-Test -M mac99,via=pmu -m 96 \
        -boot c -rtc base=localtime -snapshot \
        -drive file=os9.qcow2,format=qcow2,media=disk \
        -drive file="$run/app.iso",format=raw,id=cd,if=ide,index=2,media=cdrom,readonly=on \
        -g 1024x768x32 -prom-env 'vga-ndrv?=true' -prom-env 'auto-boot?=true' \
        -netdev user,id=lab,restrict=on,ipv6=off,net=10.0.$subnet.0/24,hostfwd=tcp:127.0.0.1:19862-10.0.$subnet.15:19862 \
        -device sungem,netdev=lab -qmp unix:pink/lab.sock,server=on,wait=off \
        -monitor none -serial none -parallel none -display none -pidfile pink/lab.pid
    identity="Next Identity"
done
