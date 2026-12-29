#!/bin/sh
# Guest regressions for the restricted, disposable three-boot and volume labs.
set -eu
umask 077
cd "$(dirname "$0")/.."
export NATIVE_CLASSIC=1 CLASSIC_MCP_PORT=19862 CLASSIC_MCP_LAB_MODE=http
unset NODE_EXTRA_CA_CERTS
run=$(node --input-type=module -e 'import {labProfile} from "./tools/classic-profile.mjs";console.log(labProfile())')
q() { node tools/native-qmp.mjs "$@"; }
boundary() { node tools/classic-boundary.mjs "$@"; }
lab() { node tools/classic-lab.mjs "$@"; }
setup_tls() {
    q status-window preferences stop-server toggle-https export-certificate setup-keys
    q close-preferences preferences export-certificate screen
    echo 'Check the two lines of SHA-256 in scratch/classic/check.png before the trust phase.'
}
volume=false
case "$1" in volume|volume-trust) volume=true ;; esac
mode() {
    export CLASSIC_MCP_LAB_MODE="$1"
    node tools/classic-mcp.mjs check --lab
    node tools/classic-sdk.mjs
    boundary live
    if "$volume"; then node tools/classic-volume-test.mjs; fi
    node tools/classic-ui-test.mjs --workflow
}
# Do not operate on a different VM or send keystrokes to a non-lab server.
subnet=2
if [ "$1" = third ]; then subnet=3; fi
status=$(q status)
echo "$status" | grep -F 'running: true' >/dev/null
if [ "$1" = clock-trust ]; then
    ports=19862
    count=1
elif "$volume"; then
    q fixture-status
    ports=19862
    count=1
else
    ports="19862 60443"
    count=2
fi
test "$(echo "$status" | grep -c HOST_FORWARD)" = "$count"
for port in $ports; do
    echo "$status" | grep -E "HOST_FORWARD.*127[.]0[.]0[.]1 +$port +10[.]0[.]$subnet[.]15 +$port " >/dev/null
done
case "$1" in
    volume)
        boundary closed
        q close-windows select-cd open select-classic open
        boundary closed
        q toggle-server
        mode http
        q status-window preferences stop-server toggle-bearer set-token toggle-server
        mode http-bearer
        setup_tls
        ;;
    first)
        boundary closed
        q close-windows select-cd open select-earlier open
        node tools/classic-log-test.mjs --upgrade
        lab install
        q status-window quit-app close-windows select-upgrade-folder open screen
        cp scratch/classic/check.png scratch/classic/finder-large.png
        q select-classic open preferences
        for value in '' 0 80a 65536; do
            q "port-$value" return toggle-server
            boundary closed
        done
        q port-60443 cancel-preferences toggle-server copy-url-shortcut
        lab url
        lab status
        q preferences
        lab preferences
        lab auto-off
        q stop-server click cancel-preferences
        boundary closed
        q toggle-server preferences
        lab auto-off
        q stop-server click close-preferences
        boundary closed
        q status-window quit-app select-classic open
        lab off
        q preferences
        lab auto-on
        q stop-server click close-preferences
        boundary closed
        q toggle-server
        echo 'PASS Cancel, automatic start on manual launch without an alias, and explicit Stop'
        node tools/classic-log-test.mjs
        mode http
        node tools/classic-log-test.mjs --errors
        q close-log status-window preferences stop-server toggle-bearer set-token toggle-server
        export CLASSIC_MCP_LAB_MODE=http-bearer
        node tools/classic-log-test.mjs
        mode http-bearer
        setup_tls
        ;;
    trust|volume-trust|clock-trust)
        # Compare the public root against the independently read display.
        test "${#2}" -eq 64
        ssl=${OPENSSL_PREFIX:-/opt/homebrew/opt/openssl}
        cc -Wall -Wextra -Werror -I"$ssl/include" -L"$ssl/lib" tests/classic_public_ca.c \
           -lssl -lcrypto -o scratch/classic/check-ca
        q close-preferences toggle-server
        export NODE_EXTRA_CA_CERTS="$run/ca.crt"
        scratch/classic/check-ca "$2" > "$NODE_EXTRA_CA_CERTS"
        if [ "$1" = clock-trust ]; then
            export CLASSIC_MCP_LAB_MODE=https
            node tools/classic-sdk.mjs
            boundary live
            q status-window quit-app
            boundary closed
            q power-key return
            exit 0
        fi
        mode https-bearer
        q status-window preferences stop-server toggle-bearer close-preferences toggle-server
        mode https
        if ! "$volume"; then
            q status-window preferences
            lab auto-off
            q stop-server click toggle-bearer toggle-startup port-60443 close-preferences
            boundary closed
            q toggle-server
            boundary closed
            export CLASSIC_MCP_PORT=60443 CLASSIC_MCP_LAB_MODE=https-bearer
            boundary live
            lab on
        fi
        q status-window quit-app
        boundary closed
        q power-key return
        ;;
    second|third)
        boundary closed
        export CLASSIC_MCP_PORT=60443 CLASSIC_MCP_LAB_MODE=https-bearer
        export NODE_EXTRA_CA_CERTS="$run/ca.crt"
        if [ "$1" = second ]; then
            # No Start command. Finder must launch the app and the saved
            # settings must bring up the protected listener on the custom port.
            node tools/classic-sdk.mjs
            boundary live
            q status-window copy-url-shortcut
            lab url
            lab on
            q preferences
            lab auto-on
            q stop-server click toggle-startup close-preferences
            boundary closed
            q toggle-server
            echo 'PASS automatic HTTPS + bearer at boot and both startup choices disabled'
        else
            boundary closed
            q close-windows select-upgrade-folder open select-classic open
            boundary closed
            q toggle-server
            boundary live 10.0.3.15
        fi
        lab off
        if [ "$1" = third ]; then
            # Exercise rollback to the old profile format and default port.
            # Switching transport and port must not disable the saved token.
            q status-window preferences stop-server toggle-https port-19862 close-preferences toggle-server
            boundary closed
            export CLASSIC_MCP_PORT=19862 CLASSIC_MCP_LAB_MODE=http-bearer
            unset NODE_EXTRA_CA_CERTS
            boundary live 10.0.3.15
            q status-window preferences stop-server toggle-bearer close-preferences toggle-server
            export CLASSIC_MCP_LAB_MODE=http
            q copy-url-shortcut
            lab url 10.0.3.15
        fi
        q status-window quit-app
        boundary closed
        q power-key return
        ;;
    *) echo 'Usage: tools/classic-suite.sh first | trust SHA256 | second | third | volume | volume-trust SHA256' >&2; exit 2 ;;
esac
if "$volume"; then echo "PASS volume suite phase $1"
else echo "PASS three-boot suite phase $1"; fi
