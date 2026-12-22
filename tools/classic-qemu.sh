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

export HOME="$PWD/classic"
test -f classic/ClassicMCP.bin
test ! -e classic/lab.sock && test ! -e classic/live || { echo 'Check existing lab first' >&2; exit 1; }
case "${1:-2}" in
    2|3) subnets=${1:-2} ;;
    paste) subnets=2 ;;
    upgrade|upgrade-startup)
        # Only the previously verified, unprovisioned 0.4.1 MacBinary.
        prior=${CLASSIC_MCP_PREVIOUS:?Supply the absolute path of the verified 0.4.1 MacBinary}
        test -f "$prior" && test ! -L "$prior"
        test "$(shasum -a 256 "$prior" | cut -d ' ' -f 1)" = e9fcc3c713860eff38cf89ddd3cf0bcf437236606a6a295dd6e697e8fa1072ca
        if [ "$1" = upgrade-startup ]; then subnets="2 2 2"; else subnets=2; fi ;;
    startup) subnets="2 2 2" ;;
    move) subnets="2 3" ;;
    *) exit 2 ;;
esac
mkdir classic/boot.lock
run=$(mktemp -d "$PWD/classic/run-XXXXXXXX")
cleanup() {
    rm -f classic/live "$run"/*.key "$run"/*.crt "$run"/*.csr "$run"/*.ext \
        "$run"/enrollment "$run"/.hcwd "$run"/route "$run"/"Unlock Code.txt" \
        "$run"/"MCP Identity" "$run"/"Next Identity" "$run"/Example.txt "$run"/app.iso "$run"/startup.qcow2
    rmdir "$run" classic/boot.lock
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
basename "$run" > classic/live
disk=os9.qcow2
snapshot=-snapshot
if [ "${1:-}" = upgrade-startup ] || [ "${1:-}" = startup ] || [ "${1:-}" = move ]; then
    # A single disposable overlay survives three boots, sharing only its own
    # app settings and keys. The base disk stays read-only throughout.
    disk="$run/startup.qcow2"
    qemu-img create -q -f qcow2 -F qcow2 -b "$PWD/os9.qcow2" "$disk"
    snapshot=
fi
for subnet in $subnets; do
    echo "Restricted QEMU boot on 10.0.$subnet.0/24"
    if [ ! -f "$run/app.iso" ]; then (
        export HOME="$run"
        dd if=/dev/zero of="$run/app.iso" bs=1048576 count=2 2>/dev/null
        hformat -l 'MCP TLS' "$run/app.iso"
        trap humount EXIT
        hcopy -m classic/ClassicMCP.bin :
        if [ "${1:-}" = upgrade ] || [ "${1:-}" = upgrade-startup ]; then
            hcopy -m "$prior" :Earlier
        fi
        # Optional inert document to open SimpleText for a clipboard test.
        # No setup random bytes or credentials are included in this image.
        if [ "${1:-}" = paste ]; then
            echo 'Synthetic paste test' > "$run/Example.txt"
            hcopy -t "$run/Example.txt" :Example
        fi
        hls -l :
    )
    fi
    qemu-system-ppc -name ClassicMCP-Test -M mac99,via=pmu -m 96 \
        -boot c -rtc base=localtime $snapshot \
        -drive file="$disk",format=qcow2,media=disk \
        -drive file="$run/app.iso",format=raw,id=cd,if=ide,index=2,media=cdrom,readonly=on \
        -g 640x480x32 -prom-env 'vga-ndrv?=true' -prom-env 'auto-boot?=true' \
        -netdev user,id=lab,restrict=on,ipv6=off,net=10.0.$subnet.0/24,hostfwd=tcp:127.0.0.1:19862-10.0.$subnet.15:19862 \
        -device sungem,netdev=lab -qmp unix:classic/lab.sock,server=on,wait=off \
        -monitor none -serial none -parallel none -display none -pidfile classic/lab.pid
done
