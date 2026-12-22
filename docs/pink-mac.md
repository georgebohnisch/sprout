# PinkMCP for Mac OS 9

One PowerPC application serves [38 native tools](native-extensions.md) directly to a local Streamable HTTP MCP client. It handles the network, JSON, screenshots, transfers and Toolbox calls. There is no Python bridge, shared directory, background helper, OAuth service or client certificate requirement.

**Start on a trusted, isolated LAN. Anyone on the permitted subnet can control the Mac in the default mode.** A fresh installation opens with **Server Stopped**, HTTP, no authentication and startup disabled. HTTP exposes the screen, clipboard, files, input and any token to observation or replay. HTTPS plus a bearer token is the recommended combination for private work. Never expose port 19862 to the internet or forward it through a router, proxy, tunnel or VPN.

## First launch

1. Copy PinkMCP to a local disk retaining both forks. Expand `PinkMCP.bin` with StuffIt Expander if necessary. Keep the [previous mTLS app](pink-mtls-history.md), its `MCP Identity` and unlock code separate. This build uses its own preferences. An existing HTTPS + bearer profile from `9f4cfd7` keeps both protections.
2. Read the warning. Choose **Edit → Preferences…** (Command-comma) to check the URL or change settings. No setup value or certificate is needed for the factory mode.
3. Choose **Start Server** locally. In a local MCP client, select Streamable HTTP and enter the displayed URL, for example `http://192.168.1.42:19862/mcp`. Leave authentication blank for factory settings. Test with `classic_mac_ping`.
4. Choose **Stop Server** to close the connection and listener. The app, log and any open Preferences window stay open. To restart, choose **Start Server** locally. **File → Quit** or Command-Q exits. An OS quit event, such as system shutdown, also exits.

### Preferences

![Native Preferences showing default connection settings while running](pink-lan-preferences.png)

Choose **Stop Server** before editing. Changes are staged. **OK** or Return saves complete settings. **Cancel**, Escape, Command-period, Command-W or the close box discards edits. Stopping the server and explicitly exporting a certificate take effect immediately. Neither OK nor Cancel starts the server.

| Use HTTPS | Require bearer token | How the client connects |
| --- | --- | --- |
| Off | Off | Default. Use the displayed HTTP URL without an Authorization header. All permitted peers have control. |
| Off | On | Use the HTTP URL and a bearer header. An observer can reuse this token. Choose a new one before switching to private work. |
| On | Off | Verify the server and use its HTTPS URL. Every permitted peer can still control it. |
| On | On | Verify the server and include a bearer header on each HTTPS request. |

**Bearer tokens.** Check **Require bearer token**. **Change** or Tab accepts exactly 32 hexadecimal digits. For example, privately generate a unique value using `openssl rand -hex 16` on a trusted machine. Paste with Command-V or type it. A valid paste clears the classic Clipboard. **New Token** generates a replacement using the app’s provisioned random source and prompts for initial setup if needed. Use **Show** while stopped to read it privately. It is masked on deactivation. Unchecking the option retains the last saved token. Rotate any token used over HTTP. Send `Authorization: Bearer <token>` on **every** request in token mode, including discovery. Never put credentials in a URL. The HTTP option lacks the transport protection required by [RFC 6750 section 5.3](https://www.rfc-editor.org/rfc/rfc6750#section-5.3).

**HTTPS setup**

1. Set the Mac’s date, time and time zone. Select **Use HTTPS** and **Set Up Keys…**. Generate 256 unique random bytes, for example with `openssl rand -hex 256` in a private terminal on a trusted modern computer. Transfer the 512 hex digits privately. Keep them out of chats, shared folders, logging and clipboard managers. Never reuse the value, a password or a sample.
2. Type the digits or use **Edit → Paste**. A paste accepts whitespace and clears the classic Clipboard on success. Choose **Create Keys** or press Return. The app generates this installation’s issuer, server key and certificate on the Mac. Discard all copies of the initial value. Anyone who retained it may be able to reproduce the credentials.
3. Choose **OK**. Reopen Preferences while stopped. **Export Certificate** (Command-E) creates `PinkMCP.pem` on the Desktop and refuses to overwrite an existing file. It contains only the public CA. Transfer it to the client and [verify the fingerprint](#client-trust) against the local display before trusting it.
4. The server uses TLS 1.3 at `https://pink-mac.home.arpa:19862/mcp`. Point that name at the address shown in the main window. Only the chosen protocol listens. TLS failure never selects HTTP.

**Launch at startup** is opt-in. Space toggles it outside token or seed entry. The app opens with the server stopped even after an automatic launch.

The [startup code](../native/pink/startup.c) uses the active System Folder’s Startup Items. It creates and resolves a [Finder application alias](https://dev.os9.ca/techpubs/mac/Toolbox/Toolbox-459.html) in Temporary Items, then moves it into place. It checks ownership, catalog IDs, file type and target with a quick [Alias Manager search](https://leopard-adc.pepas.com/documentation/mac/pdf/Files/AliasManager.pdf). Conflicting files, duplicates and unresolved aliases are left alone. Inspection is bounded to 512 entries and 32 KiB per candidate resource fork. Turn startup off before replacing the application.

### Interface references

The status panel and separate log follow the compact server windows in the user's OS 9 reference. Preferences uses real Window, Control and Menu Manager objects, native checkbox and button definitions, a system font for headings, Geneva for notes and Monaco for exact values. The masked field, rules, labels and default ring use QuickDraw. [Apple’s Appearance Manager guidance](https://dev.os9.ca/techpubs/new/ProgWithAppearanceMgr/Appearance.8.html), [Platinum layout measurements](https://macrewind.com/techpubs/mac-os-8-human-interface-guidelines/control-layout-guidelines/) and [button behavior](https://dev.os9.ca/techpubs/mac/HIGuidelines/HIGuidelines-146.html) informed the implementation. The default and cancel buttons are 58 by 20 pixels with a 12-pixel gap.

Period comparisons included [Finder Preferences](https://vintageapple.org/macbooks/pdf/Mac_OS_9_The_Complete_Reference_2000.pdf#page=99), [Internet Explorer 5 on Mac](https://help.juno.com/support/browser/msie52-start.html) and [Sherlock 2](https://vintageapple.org/macbooks/pdf/Mac_OS_9__Book_2000.pdf#page=193). PinkMCP has few enough settings for four short, labeled groups in one 426 × 388 content area. All fit at 640 × 480. Platform checks used **Mac OS 9.2.1** in QEMU. The earlier Mac OS 8 interface references do not establish Mac OS 8 binary compatibility or theme support.

### Server Status and Request Log

![Running HTTP on the isolated guest](pink-lan-status.png)

The 356 × 112 status window shows the listener state, security mode, address, requests and errors. Command-L toggles the server from the front status window. There is no session expiry. Individual requests, idle sockets, incomplete uploads and waits remain bounded so one client cannot hold the cooperative server indefinitely.

![Client IP, exact tool name, outcome and body controls](pink-lan-log.png)

* The log opens on the first start. **Hide Log**, its close box and Command-W hide it while requests continue. Choose **Show Log** or Window → Request Log (Command-2). Command-1 selects Server Status.
* Each row shows the Mac's local 24-hour time, the IPv4 peer reported by Open Transport, the MCP method or exact tool name, and the result. Proxies and QEMU forwarding can change the peer the Mac sees. The address does not come from an HTTP header. Widening the window reveals the request body length in bytes. A dash means the length isn't available or there's no body.
* **Running** changes in place to **OK**, **Error** (tool failure), **Invalid** (bad request), **Denied** (access refused) or **Failed** (transport failure). A connection that fails before a method is known can only show a generic label such as TLS handshake. The client can send multiple requests on one connection. Idle socket closure creates no row.
* Use the scroll bar, arrow keys, Page Up, Page Down and Home to review earlier rows. End resumes following new requests. **Clear Log** or Command-K clears completed entries. A running request and the session totals remain. The images above come from isolated tests with synthetic data.
* The [summary ring](../native/pink/activity.c) holds 128 rows in 1,536 bytes plus counters and a 128-byte preview index. It uses built-in names and redraws visible rows up to five times a second. Totals span starts and stops until Quit. There is no log file.

![A synthetic screenshot request in Request Detail](pink-lan-detail.png)

**Capture Bodies** starts unchecked each launch. Check it to retain the next eligible requests in memory. Double-click a row, or select it and choose **View Request** or Return. Drag to select, use Command-A for all text and Command-C or **Copy** to copy the selection or the whole preview. The scrollbar, arrow keys, Page Up, Page Down, Home and End navigate longer previews. Close with Command-W or Escape.

Only eight previews are retained, each in a 1,024-byte slot including its terminator. The optional buffer uses about 8 KiB plus the open TextEdit view. The inspector formats a JSON-RPC preview from parsed values. It keeps known method and tool names, numeric IDs, coordinates, bounds, numeric limits and flags. It masks free-form strings, paths, typed text, clipboard text, base64, string IDs, metadata, unknown fields and their values. Headers, tokens and responses are never copied into previews. Requests rejected at the access gate have no body. Large requests and clipped previews are marked **Truncated**. Redacted or clipped previews are for inspection and may be incomplete.

An older summary can remain after its preview expires. An open preview clears on eviction. Turning off capture wipes and frees the buffer. **Clear Log** erases the saved previews and completed summaries. Quit clears both histories. Anything explicitly copied to the Clipboard is independent of these histories.

## Client trust

Keep all clients and the Mac on the same trusted private subnet. Never publish the port, configure router forwarding or use a public tunnel. There is no discovery service, UPnP mapping or alternate listener.

1. Compare the **certificate** SHA-256 fingerprint to both lines in the Mac's local Preferences window. Ignore colons and case. A hash of the text file itself will differ. Reject any mismatch, including when the file arrived via a trusted share. The commands below use [OpenSSL x509](https://docs.openssl.org/3.0/man1/openssl-x509/) or Node 22. Run one from the directory containing the exported PEM.
2. Give the verified file to the individual client. Keep TLS validation on. A CA trusted by a whole OS or process can affect other connections too. Prefer an isolated client profile and protect the PEM from substitution.
3. Map `pink-mac.home.arpa` to the IP displayed by PinkMCP in private DNS, or add a hosts entry on the client. For example, `192.168.1.42 pink-mac.home.arpa`. On macOS and Linux the file is `/etc/hosts`. On Windows it is `%SystemRoot%\System32\drivers\etc\hosts`. Use the real current address. Keep the URL `https://pink-mac.home.arpa:19862/mcp`. The certificate identifies this DNS name. TLS clients should use it even when the address changes. The name uses the [private home namespace](https://www.rfc-editor.org/rfc/rfc8375.html).
4. Enable certificate verification and use the same DNS name in the URL. If **Require bearer token** is checked, set the Authorization header on every request. With that option off, omit Authorization entirely. Unexpected, duplicated or malformed credentials fail.

```sh
# macOS or Linux with OpenSSL
openssl x509 -in PinkMCP.pem -noout -fingerprint -sha256

# Windows PowerShell, macOS or Linux with Node 22
node -e "console.log(new (require('node:crypto').X509Certificate)(require('node:fs').readFileSync('PinkMCP.pem')).fingerprint256)"
```

### Connection examples

These are **local client** examples. A cloud-only connector cannot reach a private LAN address. The guest accepts native clients without an Origin header. Avoid browser connectors or public forwarding. MCP traffic can stay local while a client still sends results to its model provider. Consider what is visible on the Mac before giving an agent control.

For the factory mode, substitute the actual HTTP URL in either client. In the Claude Code JSON below remove the `headers` property and the preceding comma. In the Codex command omit `--bearer-token-env-var PINK_TOKEN`. No CA variables are needed for HTTP. In HTTPS mode without a token, keep CA trust and omit the token options. When connecting over HTTP with a token, use a disposable secret appropriate for an isolated lab.

```sh
# Example only. These commands would register the server in the chosen client.
claude mcp add --transport http pink http://192.168.1.42:19862/mcp
codex mcp add pink --url http://192.168.1.42:19862/mcp
```

The following examples use **HTTPS with a token**.

**Claude Code.** The [MCP configuration guide](https://code.claude.com/docs/en/mcp) covers HTTP servers, header values and environment expansion. For [custom CA trust](https://code.claude.com/docs/en/network-config) set `NODE_EXTRA_CA_CERTS` before launching the client. Supply `PINK_TOKEN` via a private prompt or password manager in that same environment. The following configuration uses an environment reference to keep the secret out of the JSON file. Review the trust of the project and tools before enabling them.

```json
{
  "mcpServers": {
    "pink": {
      "type": "http",
      "url": "https://pink-mac.home.arpa:19862/mcp",
      "headers": { "Authorization": "Bearer ${PINK_TOKEN}" }
    }
  }
}
```

**Codex CLI.** The [MCP configuration reference](https://developers.openai.com/codex/mcp/) documents `bearer_token_env_var`. The [Codex HTTP client source](https://github.com/openai/codex/blob/main/codex-rs/http-client/src/custom_ca.rs) supports `CODEX_CA_CERTIFICATE` for PEM trust. Check that the installed version's MCP transport honors the variable before relying on this example. If certificate validation fails, stop and check the name, CA and client support. Avoid disabling validation.

```sh
# macOS / Linux example, for a future local client shell
export NODE_EXTRA_CA_CERTS="$PWD/PinkMCP.pem"   # Claude Code or Node
export CODEX_CA_CERTIFICATE="$PWD/PinkMCP.pem"  # Codex
# Load PINK_TOKEN privately first. This command registers a server.
codex mcp add pink --url https://pink-mac.home.arpa:19862/mcp --bearer-token-env-var PINK_TOKEN
```

```powershell
# Windows PowerShell environment for the chosen client
$env:NODE_EXTRA_CA_CERTS = (Resolve-Path .\PinkMCP.pem).Path
$env:CODEX_CA_CERTIFICATE = (Resolve-Path .\PinkMCP.pem).Path
```

The optional one-shot diagnostic client supports four explicit modes. For example, run `node tools/pink.mjs check 192.168.1.42 http` for a new installation. Replace the IP and final argument to match the Mac. Select `http-bearer`, `https` or `https-bearer` as appropriate. Supply `PINK_CA_FILE` for HTTPS and `PINK_TOKEN` privately for bearer mode. Omitting the mode outside QEMU retains the previous diagnostic default of `https-bearer`. It never retries under a different security policy.

### DHCP and local scope

The app uses [Open Transport interface settings](https://dev.os9.ca/techpubs/mac/OpenTransport/OpenTransport-140.html) to bind one [private IPv4](https://www.rfc-editor.org/rfc/rfc1918#section-3) address on TCP 19862. It allows peers in the connected subnet, restricted further to the same /24. A missing or malformed netmask, public address, self, subnet broadcast or network address fails closed. The server rejects Origin headers, unexpected Host values and common proxy forwarding headers. An HTTP Host must match the bound address or the fixed server name with the exact port. See the [MCP Streamable HTTP security considerations](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports). Local networks and IP filters alone do not establish client identity.

While running, PinkMCP checks the interface about once a second and before authorizing requests. An address change, netmask change or lookup failure stops the server. Confirm the new network and choose **Start Server** locally. Update an HTTP client’s IP URL or update the HTTPS name in private DNS or the client’s hosts file. The certificate and token can stay the same. This prototype has a single fixed DNS name. It cannot distinguish trusted devices from other machines on the same LAN, or reliably identify a forwarding device that rewrites source addresses. Never forward this port.

## Storage and recovery

* There is no verified system CSPRNG on this test installation. The [Mbed TLS provisioning guidance](https://mbed-tls.readthedocs.io/en/latest/kb/how-to/how_to_integrate_nv_seed/) describes the need for unique initial random data. This build supplies two 128-byte entropy polls from a 256-byte CSPRNG input. A simple diversity check rejects obvious placeholders but cannot certify randomness.
* The Mbed TLS HMAC DRBG generates a fresh successor on each initialization of an existing identity. The app stages the record, checks it, renames or exchanges the file, flushes and reads it back before permitting TLS traffic. There is no clock or Toolbox random fallback. The entropy callback fails closed if asked for more bytes. A future DRBG reseed requiring additional randomness can require a local restart. Restarting from saved state adds no new independent entropy.
* `System Folder:Preferences:MCP TLS Server` stores selected modes and, when provisioned, the server’s P-256 key, public certificates, bearer token and successor seed **in clear on the local disk**. The checksum catches corruption. It cannot protect against a malicious writer. The issuer private key is discarded after signing. The app exports only a public certificate. Direct tool paths to the internal state are blocked. Classic Mac OS has no isolation from other software or a person with full desktop access. Trust all operators and software on this Mac.
* Do not clone the record or restore an old one. If the initial value, disk, key or successor seed may have leaked, retire the whole installation identity. If only the bearer leaked, stop the server and use **New Token**, then OK. The certificate ends at midnight UTC on the date 365 days after setup. For renewal, rollback, compromise or loss, quit the app, retire the old record securely, generate new random input on a trusted machine and repeat setup. Remove old trust and verify the new fingerprint. Never use a previous seed.
* Error -202 indicates a storage, integrity or save problem. Check the local Preferences folder and available space. Errors -204 and -205 require checking clocks, time zone, certificate validity and identity. A connection failure can also mean the server is stopped, the subnet differs, the port is busy or the client doesn't support the required TLS settings. Five rejected credentials in quick succession trigger a three-second pause. HTTP 401 in token mode requires a valid bearer and HTTP 429 calls for waiting before retrying.

## Reproduce the QEMU test

Use the [toolchain, dependencies and SDK](native-https.md) plus the checked Monocypher 4.0.3 archive from the paired project. Supply a standalone read-only `scratch/os9.qcow2` clone. Keep original images, credentials and real client settings out of the lab. The commands assume Node 22 and Homebrew OpenSSL on Apple Silicon.

```sh
set -eu
umask 077
tools/pink-build.sh
tools/pink-unit.sh
node tools/pink-stage.mjs preview
cc -Wall -Wextra -Werror -I/opt/homebrew/opt/openssl/include -L/opt/homebrew/opt/openssl/lib tests/pink_public_ca.c -lssl -lcrypto -o scratch/pink/check-ca
tools/pink-qemu.sh move
```

The launcher runs two cold boots on a disposable overlay with restricted slirp, IPv6 off, a private QMP socket, no host shares and only `127.0.0.1:19862` forwarded. The guest first uses `10.0.2.15`. In a second shell, check the QMP status and let Finder finish booting. Acknowledge the cloned image’s disk check if shown. Keep the default guest window positions. All setup input below is synthetic.

```sh
set -eu
umask 077
export NATIVE_PINK=1
pink_guest() { node tools/native-qmp.mjs "$@"; }
check_pink_mode() {
  export PINK_LAB_MODE="$1"
  node tools/pink.mjs check --lab
  node tools/pink-sdk.mjs
  node tools/pink-boundary.mjs live "${2:-10.0.2.15}"
  node tools/pink-ui-test.mjs --workflow
}
pink_guest status close-windows select-cd open select-pink open
node tools/pink-boundary.mjs closed
pink_guest preferences toggle-https toggle-bearer toggle-startup cancel-preferences toggle-server
PINK_LAB_MODE=http node tools/pink-log-test.mjs
check_pink_mode http
pink_guest status-window preferences stop-server toggle-bearer set-token toggle-server
PINK_LAB_MODE=http-bearer node tools/pink-log-test.mjs
check_pink_mode http-bearer
pink_guest status-window preferences stop-server toggle-https export-certificate setup-keys
pink_guest close-preferences preferences export-certificate screen
```

Read the two public fingerprint lines from the guest. Set `FP` to the 64 lowercase hex digits. The test driver generates fresh setup input and types it privately. It uses an owner-only `fixture.key` for the synthetic bearer. The same fixture in two modes is only for this disposable regression. `check-ca` requires an initially untrusted chain and matches its public root against the local display. It never sends a tool request before verification.

```sh
pink_guest close-preferences toggle-server
run="$PWD/scratch/pink/$(cat scratch/pink/live)"
scratch/pink/check-ca "$FP" > "$run/ca.crt"
export NODE_EXTRA_CA_CERTS="$run/ca.crt"
check_pink_mode https-bearer
pink_guest status-window preferences stop-server toggle-bearer close-preferences toggle-server
check_pink_mode https
pink_guest status-window preferences stop-server toggle-bearer close-preferences toggle-server
export PINK_LAB_MODE=https-bearer
```

For the startup test, copy the **MCP TLS** guest CD to the guest hard disk using Finder. Quit the CD app. Open the hard disk copy, enable **Launch at startup**, press OK and choose **Start Server**. Check the alias in Startup Items. Quit, confirm `node tools/pink-boundary.mjs closed`, and shut down the guest normally. On the second boot, wait for PinkMCP to open with the server stopped at `10.0.3.15`. Use the same second shell for the final commands.

```sh
pink_guest status
node tools/pink-boundary.mjs closed
pink_guest preferences toggle-startup close-preferences toggle-server
check_pink_mode https-bearer 10.0.3.15
pink_guest quit-app
node tools/pink-boundary.mjs closed
pink_guest power-key return
```

Confirm shutdown in Finder if necessary. The launcher cleans the temporary overlay, fixture and CA on normal exit. The stock SDK uses [process-scoped CA trust](https://nodejs.org/api/cli.html#node_extra_ca_certsfile) and a loopback-only resolver. The full workflow uses the same official SDK with the [one-shot client](../tools/pink-client.mjs) to handle Mac OS foreground app switches. No client process remains running.

## Verification on Vega

Mac OS 9.2.1, QEMU mac99, 96 MB, PowerPC MacBinary SHA-256 `b1bdfd751c5120d1a3e315b79bdb0a8346813173b683fb4a0570dac9804bd8cf`. The four images above were captured directly from the disposable guest with synthetic requests.

| Check | Observed result |
| --- | --- |
| HTTP, HTTP + bearer, HTTPS, HTTPS + bearer | In each mode the stock MCP TypeScript SDK 2.6.0 on Node 22.17.1 listed 38 tools and pinged the guest. The SDK workflow invoked all 38 successfully in each mode, including PNG, SimpleText, input, clipboard, dialogs, search, copy, rename, move, no-overwrite refusal and byte-identical two-fork MacBinary transfer. MCP revision 2026-07-28. |
| Client discovery | Installed Codex CLI 0.166.0 discovered 38 tools both with and without a bearer over HTTP. An isolated stdio app-server process used [`mcpServerStatus/list`](https://developers.openai.com/codex/app-server/) with the QEMU loopback URL and the guest IP Host header, temporary home directories and loopback-only outbound access. This was discovery only, with no prompts or persistent configuration changes. Claude Code, ChatGPT, Codex over TLS, Mac OS 8 and physical hardware remain unverified with this build. |
| Boundaries | The opposite protocol failed in every mode. Both HTTPS modes rejected a wrong name and an untrusted CA. Export matched the public root. Unexpected Host, Origin, proxy and duplicate headers failed. Missing, malformed and wrong tokens failed, including a sensitive call and a reused connection. Five failures triggered throttling. Draft cancellation kept the prior token, saving a replacement rejected it. |
| UI and resource use | Two full button stop/start cycles. Stopping during a partial request or a ten-second window wait closed the connection without returning a tool result. Preferences stayed open when stopping. No listener before Start or after Stop or Quit. 144 pings per mode with unchanged reported free heap before and after each run. Inspector checked through its controls, double-click, select/copy, correct coordinates, missing and denied requests, oversized redaction and eviction while open. |
| Cold boot and address change | Verified the local app and the startup alias with a 552-byte resource fork. After a cold boot from `10.0.2.15` to `10.0.3.15`, PinkMCP opened with the server stopped. Turning startup off removed only the alias. All 38 tools passed over HTTPS with the original CA and bearer. Explicit HTTP without a token also survived an app restart, and reselecting both protections reused the saved keys. A lease change during a live connection was not simulated. |
| Native sanitizer tests | Both builds passed, including 10,000 summary events, bounds and redaction, integer extremes, private subnet and netmask cases, four mode encodings, protected legacy decoding, malformed settings and request guards. |
