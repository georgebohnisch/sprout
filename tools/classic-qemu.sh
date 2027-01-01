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
test -f classic/Sprout.bin
test ! -e classic/lab.sock && test ! -e classic/live || { echo 'Check existing lab first' >&2; exit 1; }
mode=${1:-2}
nic=52:54:00:12:34:56
# Exercise a second Mac's generated HTTPS name in the foreground dialog fixture.
if [ "$mode" = dialog ]; then nic=52:54:00:12:34:57; fi
case "$mode" in
    updates) subnets=2 ;;
    volume|bad-clock|dialog|screen|wake) subnets=2 ;;
    hostname)
        # Unprovisioned fixed-name build. Its keys are created only on this disposable disk.
        subnets=2
        prior=${SPROUT_PREVIOUS:?Supply the pre-hostname lab build}
        test -f "$prior" && test ! -L "$prior"
        case "$(shasum -a 256 "$prior" | cut -d ' ' -f 1)" in
            eccc0c8db1e998b5129deb8a6dd3b790c4e0f00af2f7f8609da95a9bfd94bc91|d63b54c28701b9ab4f4261647f7b1b2e45b1f48f0ece19c8d21060df5df8b217) ;;
            *) echo 'Expected the verified fixed-name Sprout MacBinary.' >&2; exit 1 ;;
        esac
        ;;
    2|3) subnets=${1:-2} ;;
    paste) subnets=2 ;;
    upgrade|upgrade-startup|suite)
        # Only the previously verified, unprovisioned 0.4.9 MacBinary.
        prior=${CLASSIC_MCP_PREVIOUS:?Supply the absolute path of the verified 0.4.9 MacBinary}
        test -f "$prior" && test ! -L "$prior"
        test "$(shasum -a 256 "$prior" | cut -d ' ' -f 1)" = d06d1a2c67a7df22bcf367d57606861e425ec39bf4cc1b21d81545ab0cd205fc
        case "$1" in
            suite) subnets="2 2 3" ;;
            upgrade-startup) subnets="2 2 2" ;;
            *) subnets=2 ;;
        esac ;;
    startup|clock) subnets="2 2 2" ;;
    move) subnets="2 3" ;;
    *) exit 2 ;;
esac
mkdir classic/boot.lock
run=$(mktemp -d "$PWD/classic/run-XXXXXXXX")
cleanup() {
    rm -f classic/live "$run"/*.key "$run"/*.crt "$run"/*.csr "$run"/*.ext \
        "$run"/enrollment "$run"/.hcwd "$run"/route "$run"/"Unlock Code.txt" \
        "$run"/"MCP Identity" "$run"/"Next Identity" "$run"/Example.txt "$run"/fixture.iso "$run"/app.iso "$run"/startup.qcow2
    rmdir "$run" classic/boot.lock
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
basename "$run" > classic/live
disk=os9.qcow2
snapshot=-snapshot
if [ "$mode" = suite ] || [ "$mode" = upgrade-startup ] || [ "$mode" = startup ] || [ "$mode" = move ] || [ "$mode" = clock ]; then
    # A single disposable overlay survives three boots, sharing only its own
    # app settings and keys. The base disk stays read-only throughout.
    disk="$run/startup.qcow2"
    qemu-img create -q -f qcow2 -F qcow2 -b "$PWD/os9.qcow2" "$disk"
    snapshot=
fi
boot=0
for subnet in $subnets; do
    boot=$((boot + 1))
    clock=localtime
    # Generate a disposable identity in the past. Check a broken clock,
    # then a normal clock with an expired certificate. Never touch host time.
    case "$mode:$boot" in
        clock:1) clock=2024-07-15T12:00:00 ;;
        clock:2|bad-clock:1) clock=2015-07-15T12:00:00 ;;
    esac
    echo "Restricted QEMU boot on 10.0.$subnet.0/24"
    if [ ! -f "$run/app.iso" ]; then (
        export HOME="$run"
        dd if=/dev/zero of="$run/app.iso" bs=1048576 count=2 2>/dev/null
        hformat -l 'MCP TLS' "$run/app.iso"
        trap humount EXIT
        hcopy -m classic/Sprout.bin :
        if [ "$mode" = dialog ]; then
            hcopy -m classic/DialogTest.bin :
        elif [ "$mode" = screen ]; then
            hcopy -m classic/ScreenTest.bin :
        fi
        if [ "$mode" = hostname ] || [ "$mode" = suite ] || [ "$mode" = upgrade ] || [ "$mode" = upgrade-startup ]; then
            hcopy -m "$prior" :Earlier
        fi
        # Optional inert document to open SimpleText for a clipboard test.
        # Use only synthetic documents on the test disc.
        if [ "$mode" = paste ]; then
            echo 'Synthetic paste test' > "$run/Example.txt"
            hcopy -t "$run/Example.txt" :Example
        fi
        hls -l :
    )
    fi
    set --
    if [ "$mode" = volume ]; then
        # A separate, disposable read-only HFS CD. Finder can eject it while
        # the server stays on its original application disc.
        (
            export HOME="$run"
            dd if=/dev/zero of="$run/fixture.iso" bs=1048576 count=2 2>/dev/null
            hformat -l 'Volume Fixture' "$run/fixture.iso"
            humount
        )
        set -- -drive "file=$run/fixture.iso,format=raw,id=fixture,if=ide,index=3,media=cdrom,readonly=on"
    fi
    extra=
    if [ "$mode" = updates ]; then
        # Fixed API and asset routes only. TLS and name checks stay in the guest.
        grep -q '^SPROUT_UPDATE_LAB:.*=ON$' classic/CMakeCache.txt
        extra=",guestfwd=tcp:10.0.2.100:443-cmd:/usr/bin/nc -w 15 api.github.com 443"
        extra="$extra,guestfwd=tcp:10.0.2.101:443-cmd:/usr/bin/nc -w 30 release-assets.githubusercontent.com 443"
    fi
    if [ "$mode" = suite ]; then
        # Both forwards are loopback only. The app must respond on exactly
        # one of the two at a time, and neither while stopped.
        extra=",hostfwd=tcp:127.0.0.1:60443-10.0.$subnet.15:60443"
    fi
    qemu-system-ppc -name Sprout-Test -M mac99,via=pmu -m 96 \
        -boot c -rtc base="$clock" $snapshot \
        -drive file="$disk",format=qcow2,media=disk \
        -drive file="$run/app.iso",format=raw,id=cd,if=ide,index=2,media=cdrom,readonly=on \
        "$@" -g 640x480x32 -prom-env 'vga-ndrv?=true' -prom-env 'auto-boot?=true' \
        -netdev user,id=lab,restrict=on,ipv6=off,net=10.0.$subnet.0/24,hostfwd=tcp:127.0.0.1:19862-10.0.$subnet.15:19862"$extra" \
        -device sungem,netdev=lab,mac="$nic" -qmp unix:classic/lab.sock,server=on,wait=off \
        -monitor none -serial none -parallel none -display none -pidfile classic/lab.pid
done
