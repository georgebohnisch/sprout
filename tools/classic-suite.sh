#!/bin/sh
# Guest regressions for the restricted, disposable QEMU labs.
set -eu
umask 077
cd "$(dirname "$0")/.."
export NATIVE_CLASSIC=1 CLASSIC_MCP_PORT=19862 CLASSIC_MCP_LAB_MODE=http
unset NODE_EXTRA_CA_CERTS CLASSIC_MCP_LAB_HOST
case "$1" in
    first|trust|second|third|hostname|hostname-trust) export CLASSIC_MCP_LAB_HOST=pink-mac.home.arpa ;;
    volume-trust) export CLASSIC_MCP_LAB_HOST=lab-g3.home.arpa ;;
    dialog|dialog-trust) export CLASSIC_MCP_LAB_HOST=sprout-6c9021ea.home.arpa ;;
esac
run=$(node --input-type=module -e 'import {labProfile} from "./tools/classic-profile.mjs";console.log(labProfile())')
q() { node tools/native-qmp.mjs "$@"; }
boundary() { node tools/classic-boundary.mjs "$@"; }
lab() { node tools/classic-lab.mjs "$@"; }
first_launch() {
    boundary closed
    q close-windows select-cd open select-sprout open wait-stopped
    boundary closed
    q toggle-server wait-running
}
setup_tls() {
    q status-window preferences stop-server toggle-https
    if "$volume"; then
        q host-bad..name return toggle-server
        boundary closed
        q host-lab-g3.home.arpa
    fi
    q close-preferences
    boundary closed
    if "$volume"; then
        # This fixture has automatic start off. Check saved HTTPS and bearer
        # settings on a new launch before reading the public fingerprint.
        q status-window quit-app close-windows select-cd open select-sprout open wait-stopped
        boundary closed
    fi
    q preferences export-certificate screen
    echo 'Check the two lines of SHA-256 in scratch/classic/check.png before the trust phase.'
}
volume=false
case "$1" in volume|volume-trust) volume=true ;; esac
mode() {
    export CLASSIC_MCP_LAB_MODE="$1"
    node tools/sprout.mjs check --lab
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
if [ "$1" = hostname ] || [ "$1" = hostname-trust ] || [ "$1" = clock-trust ] || [ "$1" = appearance ] || [ "$1" = updates ] ||
   [ "$1" = wake ] || [ "$1" = bad-clock ] || [ "$1" = screen ] || [ "$1" = dialog ] || [ "$1" = dialog-trust ]; then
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
    wake)
        first_launch
        node tools/classic-wake-test.mjs
        q status-window toggle-server wait-stopped
        boundary closed
        q toggle-server wait-running
        node tools/classic-sdk.mjs
        # Exercise the native log and inspector alongside continued service.
        node tools/classic-log-test.mjs --json
        q status-window quit-app
        boundary closed
        q power-key return
        ;;
    screen)
        first_launch
        node tools/classic-screen-test.mjs
        q status-window quit-app
        boundary closed
        q power-key return
        ;;
    bad-clock)
        first_launch
        node tools/classic-sdk.mjs
        q cycle-link
        node tools/classic-sdk.mjs
        echo 'PASS MCP after a 6.5 second guest NIC interruption on the same address'
        q preferences stop-server toggle-https return toggle-server
        boundary closed
        q cancel-preferences status-window toggle-server wait-running
        node tools/classic-sdk.mjs
        q quit-app
        boundary closed
        q power-key return
        echo 'PASS fresh invalid clock, HTTP available, invalid HTTPS cannot be applied'
        ;;
    dialog)
        first_launch
        q preferences
        lab aim reveal
        q stop-server toggle-bearer check-token-mask cancel-preferences status-window toggle-server wait-running
        node tools/classic-dialog-test.mjs
        setup_tls
        ;;
    updates)
        # Use a fresh guest. Optional version and published SHA enable a
        # download test against that exact release, including readback.
        test "$#" = 1 || test "$#" = 3
        grep -q '^SPROUT_UPDATE_LAB:.*=ON$' scratch/classic/CMakeCache.txt
        open_updates() {
            q preferences
            lab aim updates
            q click
        }
        first_launch
        # The first automatic check must work without a visit to General.
        open_updates
        lab release-ready
        lab updates-on
        q cancel-preferences status-window check-updates
        lab release-ready
        q toggle-updates return quit-app select-sprout open toggle-server
        open_updates
        lab updates-off
        lab release-idle
        q toggle-updates cancel-preferences
        open_updates
        lab updates-off
        q toggle-updates return quit-app select-sprout open toggle-server
        open_updates
        lab updates-on
        # A previous result alone cannot enable Download on a new launch.
        lab release-ready
        lab updates
        lab release-ready
        lab update-window
        if [ "$#" = 3 ]; then
            q cancel-preferences status-window
            lab status
            lab update-link "$2"
            q cancel-preferences
            open_updates
            lab no-release "$2"
            lab aim download
            q click
            lab save-dialog
            q cancel-preferences
            lab no-release "$2"
            lab aim download
            q click save-desktop return
            sleep 1
            q click
            lab no-release "$2"
            lab aim download
            q click save-desktop return
            lab saved-release "$2" "$3"
            lab aim download
            q click save-desktop return
            lab aim-replace
            q click
            lab saved-release "$2" "$3"
        fi
        q cancel-preferences status-window
        node tools/classic-sdk.mjs
        boundary live
        q quit-app
        boundary closed
        q power-key return
        echo 'PASS automatic and manual HTTPS checks, Preferences, relaunch and MCP availability.'
        exit 0
        ;;
    appearance)
        # Install via MCP and position the pointer in a fresh guest.
        # QEMU delivers the clicks and keys. No restart for icon edits.
        snapshot() {
            q screen
            cp scratch/classic/check.png "scratch/classic/$1.png"
        }
        picker() {
            q preferences
            lab aim appearance
            q click
        }
        relaunch() {
            q quit-app close-windows select-upgrade-folder open
            snapshot "$1-finder"
            q select-sprout open about
            snapshot "$1-relaunch"
            q return toggle-server
        }
        first_launch
        lab install
        q preferences
        lab preferences
        lab aim appearance
        q click next-page return
        snapshot locked
        lab icon 0
        q cancel-preferences quit-app close-windows select-upgrade-folder open select-sprout open toggle-server
        picker
        lab aim blueberry
        q click
        snapshot draft
        q cancel-preferences
        lab icon 0
        picker
        lab aim blueberry
        q click return about
        snapshot selected-about
        q return
        lab icon 2
        relaunch selected
        lab icon 2
        picker
        lab appearance
        lab aim restore
        q click cancel-preferences
        lab icon 2
        # Exercise stopped editing, then make sure a live icon change never
        # writes the masked bearer draft to the saved connection settings.
        picker
        q stop-server next-page return toggle-server
        lab icon 3
        q preferences stop-server toggle-bearer set-token toggle-server
        export CLASSIC_MCP_LAB_MODE=http-bearer
        picker
        lab aim restore
        q click return
        lab icon 0
        relaunch classic
        lab icon 0
        boundary live
        echo 'PASS live icon change, Cancel and restore, bearer preserved across relaunch'
        "${ICON_PYTHON:-python3}" -IB tests/classic_icons.py --guest
        q status-window quit-app
        boundary closed
        q power-key return
        ;;
    hostname)
        boundary closed
        q close-windows select-cd open select-earlier open wait-stopped preferences toggle-https close-preferences
        q preferences screen
        cp scratch/classic/check.png scratch/classic/original-ca.png
        q cancel-preferences status-window quit-app close-windows select-cd open select-sprout open wait-stopped
        q preferences host-cancel.home.arpa cancel-preferences preferences export-certificate screen
        boundary closed
        echo 'Use the SHA-256 on original-ca.png for hostname-trust. Cancel must preserve that same CA.'
        ;;
    volume)
        first_launch
        node tools/classic-log-test.mjs --binary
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
        q select-sprout open preferences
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
        q status-window quit-app select-sprout open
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
    trust|volume-trust|clock-trust|dialog-trust|hostname-trust)
        # Compare the public root against the independently read display.
        test "${#2}" -eq 64
        ssl=${OPENSSL_PREFIX:-/opt/homebrew/opt/openssl}
        cc -Wall -Wextra -Werror -I"$ssl/include" -L"$ssl/lib" tests/classic_public_ca.c \
           -lssl -lcrypto -o scratch/classic/check-ca
        q close-preferences toggle-server
        export NODE_EXTRA_CA_CERTS="$run/ca.crt"
        host=$(node --input-type=module -e 'import {hostname} from "./tools/classic-profile.mjs";console.log(hostname)')
        scratch/classic/check-ca "$2" "$host" > "$NODE_EXTRA_CA_CERTS"
        if [ "$1" = hostname-trust ] || [ "$1" = clock-trust ] || [ "$1" = dialog-trust ]; then
            export CLASSIC_MCP_LAB_MODE=https
            node tools/classic-sdk.mjs
            boundary live
            if [ "$1" = hostname-trust ]; then
                # The newer app has already advanced the stored seed.
                # The original app must still read it using the same CA.
                q status-window quit-app close-windows select-cd open select-earlier open wait-stopped
                boundary closed
                q toggle-server wait-running
                lab fixed-name
                q status-window quit-app close-windows select-cd open select-sprout open wait-stopped
                q toggle-server wait-running
                node tools/classic-sdk.mjs
            fi
            if [ "$1" = dialog-trust ]; then
                node tools/classic-dialog-test.mjs
                node tools/classic-dialog-test.mjs --deadlines
            fi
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
            q close-windows select-upgrade-folder open select-sprout open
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
    *) echo 'Usage: tools/classic-suite.sh first | trust SHA256 | second | third | appearance | updates | volume | volume-trust SHA256 | hostname | hostname-trust SHA256 | bad-clock | wake | screen | dialog | dialog-trust SHA256' >&2; exit 2 ;;
esac
if [ "$1" = appearance ]; then echo 'PASS Appearance suite'
elif "$volume"; then echo "PASS volume suite phase $1"
else echo "PASS guest suite phase $1"; fi
