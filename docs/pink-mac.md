# PinkMCP for Mac OS 9

One PowerPC application serves the [38 native tools](native-extensions.md) through MCP Streamable HTTP over **TLS 1.3 with bearer authentication**. The application itself handles the network, JSON, screenshots, transfers and Toolbox calls. The modern computer runs an MCP client. No background helper, OAuth service, client certificate, shared directory or Python interpreter is needed.

**This build is a QEMU-tested prototype.** It starts with sharing off. There is no plain HTTP listener or anonymous mode. [Commit `9b98bb4`](pink-mtls-history.md) records the previous mutual TLS implementation and earlier physical iMac tests. Keep that installation, its unlock code, receipts and `MCP Identity` separate. Neither credential format works with the other version.

## First launch

1. Put the application on a trusted local disk, retaining both forks. Decode `PinkMCP.bin` with StuffIt Expander if necessary. Check Date & Time and the time zone. Leave **Launch at startup** off for testing.
2. Provision **one unique, secret value** on this installation. On a trusted modern computer use `openssl rand -hex 256` in a private terminal. Transfer the 512 hex digits privately, keeping them out of chats, shell history, logging, shared folders and clipboard managers. Use the same care as for a private key. Do not use a password, sample string, repeated value or reused seed.
3. In **Set Up HTTPS**, type the digits or use **Edit → Paste** (Command-V). Spaces and line breaks are accepted in a paste. Successful paste clears the classic Mac Clipboard. Choose **Create Keys** or press Return. The app generates its issuer, server key, certificate and 32-character token locally. Discard all copies of the initial random input. Anyone who retained that input may be able to reproduce the credentials.
4. While sharing is off, open **Edit → Preferences…** (Command-comma). Use **Export Certificate** to write the public CA to `PinkMCP.pem` on the Desktop. Transfer that public file to the client, [verify its fingerprint](#client-trust) and give the client the token privately using **Show**. **Hide** masks it again.
5. Choose **Allow Control** (Command-L in the front status window). This grants the token holder control of input, screen, clipboard, applications and files. Read the IP from the status window and configure local name resolution. **Stop Sharing** in Preferences disconnects clients and returns to the approval prompt. **Stop & Quit** exits. Approval doesn't expire, but individual socket operations, requested tool waits and abandoned uploads still have bounds.

### Preferences

![Native Preferences during sharing, with credentials masked](pink-preferences-serving.png)

* **Launch at startup** opens PinkMCP with sharing off. Space toggles the checkbox outside token entry. **OK** or Return commits the draft. **Cancel**, Escape, Command-period, Command-W and the close box discard the draft. Completing an explicit action such as exporting a public certificate or stopping sharing is independent of the draft.
* Stop sharing before changing settings. **New Token** generates a replacement. **Change** or Tab allows exactly 32 hex digits. To choose a token externally, use `openssl rand -hex 16`. A valid paste clears the Clipboard. **OK** is disabled during incomplete entry. Keep the new value private. After saving, choose **Allow Control** again and update all authorized clients. Previous sessions cannot inherit the new approval.
* **Export Certificate** (Command-E) creates only a public PEM. If the name already exists, the program refuses to replace it. Move the existing export aside before trying again.
* The [startup code](../native/pink/startup.c) uses the active System Folder’s Startup Items. It creates and resolves a [Finder application alias](https://dev.os9.ca/techpubs/mac/Toolbox/Toolbox-459.html) in Temporary Items, then moves it into place. It checks ownership, catalog IDs, file type and target with a quick [Alias Manager search](https://leopard-adc.pepas.com/documentation/mac/pdf/Files/AliasManager.pdf). Conflicting files, duplicates and unresolved aliases are left alone. Inspection is bounded to 512 entries and 32 KiB per candidate resource fork. Turn startup off before replacing the application.

### Interface references

The status panel and separate log follow the compact server windows in the user's OS 9 reference. Preferences uses real Window, Control and Menu Manager objects, native checkbox and button definitions, a system font for headings, Geneva for notes and Monaco for exact values. The masked field, rules, labels and default ring use QuickDraw. [Apple’s Appearance Manager guidance](https://dev.os9.ca/techpubs/new/ProgWithAppearanceMgr/Appearance.8.html), [Platinum layout measurements](https://macrewind.com/techpubs/mac-os-8-human-interface-guidelines/control-layout-guidelines/) and [button behavior](https://dev.os9.ca/techpubs/mac/HIGuidelines/HIGuidelines-146.html) informed the implementation. The default and cancel buttons are 58 by 20 pixels with a 12-pixel gap.

Period comparisons included [Finder Preferences](https://vintageapple.org/macbooks/pdf/Mac_OS_9_The_Complete_Reference_2000.pdf#page=99), [Internet Explorer 5 on Mac](https://help.juno.com/support/browser/msie52-start.html) and [Sherlock 2](https://vintageapple.org/macbooks/pdf/Mac_OS_9__Book_2000.pdf#page=193). PinkMCP has few enough settings for four short, labeled groups in one 426 × 354 content area. All fit at 640 × 480. Platform checks used **Mac OS 9.2.1** in QEMU. The earlier Mac OS 8 interface references do not establish Mac OS 8 binary compatibility or theme support.

### Server Status and Request Log

![PinkMCP status window on Mac OS 9](pink-https-status.png)

The 326 × 96 content area leaves space for other applications at 640 × 480. Green means **Sharing On**. The light always has a text label. The address and port identify this Mac. Requests and Errors count the entire run, including denied connections. **Stop & Quit**, Command-Q or the status close box ends sharing. Leaving the app open leaves control enabled until you stop it or the network check fails.

![Request Log showing the peer address and full MCP tool names](pink-https-log.png)

* The app opens the log when sharing first starts. **Hide Log**, the log close box and Command-W leave the server running and recording requests. Use **Show Log** or Window → Request Log (Command-2) to see it again. Command-1 selects the status window.
* Each row shows the Mac's local 24-hour time, the IPv4 peer reported by Open Transport, the MCP method or exact tool name, and the result. Proxies and QEMU forwarding can change the peer the Mac sees. The address does not come from an HTTP header. Widening the window reveals the request body length in bytes. A dash means the length isn't available or there's no body.
* **Running** changes in place to **OK**, **Error** (tool failure), **Invalid** (bad request), **Denied** (access refused) or **Failed** (transport failure). A connection that fails before a method is known can only show a generic label such as TLS handshake. The client can send multiple requests on one TLS connection. Idle socket closure creates no row.
* Use the scroll bar, arrow keys, Page Up, Page Down and Home to review earlier rows. End resumes following new requests. **Clear Log** or Command-K clears completed entries. A running request and the session totals remain. The images above come from isolated tests with synthetic data.
* The [log](../native/pink/activity.c) overwrites the oldest entry after 128 records. Its fixed array occupies 1,536 bytes plus a few counters, independent of request sizes. It stores numeric fields and uses the server's own tool catalog for names. Only visible rows are formatted. Automatic redraws are limited to five per second. No file is created. Quitting clears the history. No arguments, free-form client strings, file paths, typed text, clipboard data, credentials or response bodies are logged.

## Client trust

Keep all clients and the Mac on the same trusted private subnet. Never publish the port, configure router forwarding or use a public tunnel. There is no discovery service, UPnP mapping or alternate listener.

1. Compare the **certificate** SHA-256 fingerprint to both lines in the Mac's local Preferences window. Ignore colons and case. A hash of the text file itself will differ. Reject any mismatch, including when the file arrived via a trusted share. The commands below use [OpenSSL x509](https://docs.openssl.org/3.0/man1/openssl-x509/) or Node 22. Run one from the directory containing the exported PEM.
2. Give the verified file to the individual client. Keep TLS validation on. A CA trusted by a whole OS or process can affect other connections too. Prefer an isolated client profile and protect the PEM from substitution.
3. Map `pink-mac.home.arpa` to the IP displayed by PinkMCP in private DNS, or add a hosts entry on the client. For example, `192.168.1.42 pink-mac.home.arpa`. On macOS and Linux the file is `/etc/hosts`. On Windows it is `%SystemRoot%\System32\drivers\etc\hosts`. Use the real current address. Keep the URL `https://pink-mac.home.arpa:19862/mcp`. The certificate identifies this DNS name. TLS clients should use it even when the address changes. The name uses the [private home namespace](https://www.rfc-editor.org/rfc/rfc8375.html).
4. Configure the client with the URL and the header `Authorization: Bearer <token>` for **every** request. A native client must support TLS 1.3, the local CA, Streamable HTTP and per-request headers. The URL alone is insufficient. No secrets go in URLs. Use a private credential source, and don't commit secrets to project configuration.

```sh
# macOS or Linux with OpenSSL
openssl x509 -in PinkMCP.pem -noout -fingerprint -sha256

# Windows PowerShell, macOS or Linux with Node 22
node -e "console.log(new (require('node:crypto').X509Certificate)(require('node:fs').readFileSync('PinkMCP.pem')).fingerprint256)"
```

### Connection examples

The official MCP TypeScript SDK was tested against the guest. The Claude Code and Codex examples are for **local CLI users** and haven't been tested end to end. No desktop client registration, middleware or cloud access was set up. A service connecting from outside your LAN can't use this private address. Don't expose the Mac to make a connector work.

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

**Codex CLI.** The [configuration reference](https://developers.openai.com/codex/config-reference/) documents `bearer_token_env_var`. The [Codex HTTP client source](https://github.com/openai/codex/blob/main/codex-rs/http-client/src/custom_ca.rs) supports `CODEX_CA_CERTIFICATE` for PEM trust. Check that the installed version's MCP transport honors the variable before relying on this example. If certificate validation fails, stop and check the name, CA and client support. Avoid disabling validation.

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

For the optional diagnostic client only, set `PINK_CA_FILE` to the verified PEM path, load `PINK_TOKEN` privately and run `node tools/pink.mjs check 192.168.1.42` using the actual address. This one-shot command resolves the DNS name to the supplied private address inside that client, verifies TLS, lists the tools and calls ping. It writes no routes or credentials.

### DHCP and local scope

The app uses [Open Transport interface settings](https://dev.os9.ca/techpubs/mac/OpenTransport/OpenTransport-140.html) to bind one private IPv4 address on TCP 19862. It allows peers in the connected subnet, restricted further to the same /24. A missing or malformed netmask, public address, self, subnet broadcast or network address fails closed. All browser Origin headers and unexpected Host values are rejected. See the [MCP Streamable HTTP security considerations](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports). Local networks and IP filters alone do not establish client identity.

While sharing, the event loop checks the interface about once a second. A changed address or mask or a lookup failure stops sharing. Confirm the network, allow control locally and update private DNS or the client's hosts entry to the new address. The certificate and token can stay the same. Use one server per configured DNS name. This prototype has a single fixed name.

## Storage and recovery

* There is no verified system CSPRNG on this test installation. The [Mbed TLS provisioning guidance](https://mbed-tls.readthedocs.io/en/latest/kb/how-to/how_to_integrate_nv_seed/) describes the need for unique initial random data. This build supplies two 128-byte entropy polls from a 256-byte CSPRNG input. A simple diversity check rejects obvious placeholders but cannot certify randomness.
* The Mbed TLS HMAC DRBG generates a fresh successor on each launch. The app stages the record, checks it, renames or exchanges the file, flushes and reads it back before permitting any network traffic. There is no clock or Toolbox random fallback. The entropy callback fails closed if asked for more bytes. A future DRBG reseed requiring additional randomness can require a local restart. Restarting from saved state adds no new independent entropy.
* `System Folder:Preferences:MCP TLS Server` contains the server's P-256 key, public certificates, bearer token and successor seed **in clear on the local disk**. The checksum catches corruption. It cannot protect against a malicious writer. The issuer private key is discarded after signing. The app exports only a public certificate. Direct tool paths to the internal state are blocked. Classic Mac OS has no isolation from other software or a person with full desktop access. Trust all operators and software on this Mac.
* Do not clone the record or restore an old one. If the initial value, disk, key or successor seed may have leaked, retire the whole installation identity. If only the bearer leaked, stop sharing and use **New Token**, then OK. The certificate ends at midnight UTC on the date 365 days after setup. For renewal, rollback, compromise or loss, quit the app, retire the old record securely, generate new random input on a trusted machine and repeat setup. Remove old trust and verify the new fingerprint. Never use a previous seed.
* Error -202 indicates a storage, integrity or save problem. Check the local Preferences folder and available space. Errors -204 and -205 require checking clocks, time zone, certificate validity and identity. A connection failure can also mean sharing is off, the subnet differs, the port is busy or the client doesn't support the required TLS settings. Five rejected credentials in quick succession trigger a three-second pause. HTTP 401 requires a valid bearer and HTTP 429 calls for waiting before retrying.

## Reproduce the QEMU test

Use the [toolchain, dependencies and SDK](native-https.md) plus the separately checked Monocypher 4.0.3 archive from the paired project. Supply a standalone read-only `scratch/os9.qcow2` **clone**. Never use an original working image or live credentials. Use Node 22 for the following commands. The shell examples assume Homebrew OpenSSL on Apple Silicon.

```sh
tools/pink-build.sh
tools/pink-unit.sh
node tools/pink-stage.mjs preview
cc -Wall -Wextra -Werror -I/opt/homebrew/opt/openssl/include -L/opt/homebrew/opt/openssl/lib tests/pink_public_ca.c -lssl -lcrypto -o scratch/pink/check-ca
tools/pink-qemu.sh paste
```

The preview creates an app-only directory in scratch and checks MacBinary, Finder type, creator and both forks. The VM uses a new snapshot, 96 MiB, restricted user networking, no shares and the single forward `127.0.0.1:19862`. QMP uses a local Unix socket. In a separate terminal wait for Finder, handling any startup prompt before sending the next keys.

```sh
export NATIVE_PINK=1
node tools/native-qmp.mjs status close-windows select-cd open sample-text open
# If Finder asks which application should open Example, select SimpleText.
node tools/native-qmp.mjs choose-simpletext
# Check that SimpleText is in front before the next command.
node tools/native-qmp.mjs copy-setup select-pink open paste-setup return
node tools/pink-boundary.mjs closed
node tools/native-qmp.mjs preferences export-certificate screen
```

`copy-setup` generates a throwaway CSPRNG value in the test driver, enters it into an unsaved guest document, copies it and closes the document without saving. Never capture the screen during entry. `paste-setup` uses the actual Command-V handler. Alternatively use `tools/pink-qemu.sh 2` without the sample document and `select-pink open setup-keys` after opening the CD. The setup key driver types the same length of random data directly. Neither route loads an existing enrollment.

Inspect `scratch/pink/check.png` privately and copy the two lines of the public CA fingerprint into `FP`, lower-case, without spaces. The test helper rejects the initial TLS handshake, sends no MCP request and saves the public root only if it matches the displayed SHA-256 value. Use a fresh session for all subsequent verified TLS connections.

```sh
set -eu
umask 077
node tools/native-qmp.mjs set-token preferences toggle-startup cancel-preferences allow-pink
run="$PWD/scratch/pink/$(cat scratch/pink/live)"
scratch/pink/check-ca "$FP" > "$run/ca.crt"
node tools/pink.mjs check --lab
NODE_EXTRA_CA_CERTS="$run/ca.crt" node tools/pink-sdk.mjs
node tools/pink-boundary.mjs live
node tools/pink-ui-test.mjs --workflow
node tools/native-qmp.mjs quit-app
node tools/pink-boundary.mjs closed
node tools/native-qmp.mjs power-key return
```

The SDK-only test uses stock fetch with process-scoped [CA trust](https://nodejs.org/api/cli.html#node_extra_ca_certsfile) and a test-process resolver restricted to loopback. The full workflow uses the same official SDK with the [one-shot client's HTTPS transport](../tools/pink-client.mjs), including app-switch connection handling. Only the disposable lab uses `fixture.key`, a throwaway bearer, and `ca.crt`, the verified public root. The VM launcher removes them and the overlay on normal shutdown.

To check persistence use `tools/pink-qemu.sh move`. This boots one disposable overlay twice, first at `10.0.2.15` and then at `10.0.3.15`. On boot one, copy the CD to the guest hard disk, quit the CD app, open the local copy, select **Launch at startup** and press OK. Inspect the resulting startup alias. Quit and shut down normally. On boot two, test `closed` before approval, turn startup off with OK, approve locally and repeat both client checks with the same CA and token. Confirm only the alias was removed. The `startup` mode offers three boots on one subnet for the [moved-folder and final Finder-only boot regression](pink-mtls-history.md#preferences).

### Verification record

| Run on Mac OS 9.2.1 | Observed result |
| --- | --- |
| Final MacBinary | `eae36efee0805dca176dc08d7b8b35298943d604c395ab63ae7c37f993d20b46`, 648,192 bytes. APPL/McPk data 647,434 bytes and resource fork 428 bytes. |
| Native UI and provisioning | Command-V from a synthetic SimpleText document, empty Clipboard afterward, public CA export matching the independently verified TLS root, 32-digit replacement, disabled incomplete OK, actual Cancel after New Token and startup draft, previous token accepted and no alias created. Two fresh installations produced distinct fingerprints. |
| Official SDK 2.6.0 on Node 22.17.1 | TLS 1.3, MCP 2026-07-28. Stock transport discovered 38 tools and received pong. The diagnostic client confirmed all names were unique. The full workflow called all 38 successfully and exercised negative paths. It checked real PNG output, SimpleText editing, save, dialogs, input, clipboard, file search, copy, rename, move, no-overwrite errors and a byte-identical two-fork MacBinary round trip. |
| Negative and lifecycle checks | No service before approval, after Stop Sharing or after quit. Rejected untrusted CA, mismatched DNS name, plaintext, bad Host, Origin, repeated or malformed Authorization, wrong or missing token including a screenshot request, rate-limit violations and missing auth on a reused connection. The app relaunched with sharing off and accepted the saved credential after approval. |
| Earlier HTTPS build before final UI adjustments | `d67e712eadbcf976b241afd4d63a99c01e6e146f8c6dd4acff496f317b63d9bb`. Also passed all 38 tools. Confirmed existing-export refusal, old token denied with 401 after committed replacement, a 552-byte resource fork in the startup alias targeting the local app, actual cold startup with sharing off, unchecking the alias and preserving the CA and token across the subnet change. |
| Resource checks | 144 pings including connection renewals, free app heap 1,808 KiB before and after. AddressSanitizer and UndefinedBehaviorSanitizer passed for the parser, 38 schemas, negative requests, access checks, subnet filters and 10,000 log exchanges. |

No production files, device settings, cloud clients or physical machines were used for these tests. Live address changes during a request, non-default appearances, very long runs, other OS versions and real Claude Code and Codex connections remain unverified.
