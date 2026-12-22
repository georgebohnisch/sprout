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
test -f secure/secure.iso
test ! -e secure/lab.sock || { echo "QMP socket in use" >&2; exit 1; }
mkdir secure/boot.lock || { echo 'TLS guest already starting' >&2; exit 1; }
run=$(mktemp -d "$PWD/secure/run-XXXXXXXX")
cleanup() {
    rm -f secure/live
    rm -f "$run"/*.key "$run"/*.der "$run"/*.crt "$run"/*.csr "$run"/*.ext \
        "$run"/.hcwd "$run"/random "$run"/epoch "$run"/private.iso
    rmdir "$run" secure/boot.lock
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
(
    cd "$run"
    export HOME="$run"
    # Test-only trust domain, no host keychain access or persistent seed.
    openssl req -new -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -noenc \
      -keyout ca.key -out ca.crt -days 1 -sha256 -subj '/CN=QEMU Lab Issuer' \
      -addext basicConstraints=critical,CA:TRUE,pathlen:0 -addext keyUsage=critical,keyCertSign,cRLSign
    issue() {
        openssl req -new -newkey ec -pkeyopt ec_paramgen_curve:P-256 -noenc \
          -keyout "$1.key" -out "$1.csr" -subj "/CN=Test $1"
        printf '%s\n' 'basicConstraints=critical,CA:FALSE' 'keyUsage=critical,digitalSignature' \
          "extendedKeyUsage=$2" > "$1.ext"
        if test "$1" = server; then echo 'subjectAltName=IP:127.0.0.1' >> "$1.ext"; fi
        openssl x509 -req -in "$1.csr" -CA ca.crt -CAkey ca.key -set_serial "$3" \
          -days 1 -sha256 -extfile "$1.ext" -out "$1.crt"
    }
    issue server serverAuth 2
    issue client clientAuth 3
    issue other clientAuth 4
    openssl req -new -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -noenc \
      -keyout outsider.key -out outsider.crt -days 1 -sha256 -subj '/CN=Untrusted client' \
      -addext 'basicConstraints=critical,CA:FALSE' -addext 'extendedKeyUsage=clientAuth'
    for name in ca server client; do openssl x509 -in "$name.crt" -outform DER -out "$name.der"; done
    openssl ec -in server.key -outform DER -out private.der
    openssl rand -out random 16384
    printf %s "$(date +%s)" > epoch
    dd if=/dev/zero of=private.iso bs=1048576 count=1 2>/dev/null
    hformat -l 'Run Keys' private.iso
    hcopy -r ca.der :Issuer
    hcopy -r server.der :Server
    hcopy -r client.der :Client
    hcopy -r private.der :Private
    hcopy -r random :Random
    hcopy -r epoch :Epoch
    humount
    rm -f ca.key server.key ./*.der random
)
basename "$run" > secure/live
qemu-system-ppc -name SecureMac -M mac99,via=pmu -m 96 \
    -boot c -rtc base=localtime -snapshot \
    -drive file=os9.qcow2,format=qcow2,media=disk \
    -drive file=secure/secure.iso,format=raw,id=cd,if=ide,index=2,media=cdrom,readonly=on \
    -drive file="$run/private.iso",format=raw,id=keys,if=ide,index=3,media=cdrom,readonly=on \
    -g 1024x768x32 -prom-env 'vga-ndrv?=true' -prom-env 'auto-boot?=true' \
    -netdev user,id=lab,restrict=on,ipv6=off,hostfwd=tcp:127.0.0.1:19862-10.0.2.15:19862 \
    -device sungem,netdev=lab -qmp unix:secure/lab.sock,server=on,wait=off \
    -monitor none -serial none -parallel none -display "${QEMU_DISPLAY:-none}" \
    -pidfile secure/lab.pid
