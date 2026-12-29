# Classic MCP for Mac OS 9

One PowerPC application serves [57 native tools](native-extensions.md) directly to a local Streamable HTTP MCP client. It handles the network, JSON, screenshots, transfers and Toolbox calls. There is no Python bridge, shared directory, background helper, OAuth service or client certificate requirement.

**Start on a trusted, isolated LAN. Anyone on the permitted subnet can control the Mac and run AppleScript with the user's privileges in the default mode.** A fresh installation opens with **Server Stopped**, HTTP, no authentication and startup disabled. HTTP exposes the screen, clipboard, files, input and any token to observation or replay. HTTPS plus a bearer token is the recommended combination for private work. Never expose the server port to the internet or forward it through a router, proxy, tunnel or VPN.

**Updating from 0.3 or earlier** — Refresh the MCP client's tool list and update stored calls. Native names use the function name alone, such as `ping`, `screenshot` or `get_system_info`. There are no `classic_mac_` aliases. Clients may add their own namespace such as `mcp__classic__ping`. Protocol-level `ping` is separate from the `ping` tool.

## Upgrading to 0.4.9

**Client changes.** Use `get_status` for the old `heartbeat` and `get_about` reports. Drop `list_targets` and the `target` argument. Each server represents its own Mac. `ping` remains available for a minimal liveness check. `get_front_state` combines foreground app, window, menu titles, standard controls and dialog text. For a smaller PNG, try `screenshot` with `{"max_width":320,"color":"indexed"}`. Upload overwrites now apply the incoming file type, creator and supported Finder flags to the destination. Plain text edits preserve existing metadata.

1. If **Launch at startup** is checked, turn it off in the previous app and click **OK** before quitting. Keep the old copy for rollback. Never run both versions together.
2. Expand `ClassicMCP-0.4.9.bin` locally with StuffIt Expander. Open **Classic MCP** from the local hard disk. The Finder creator remains `McPk`. The existing preferences, HTTPS identity, bearer token and log files stay in place. No conversion, key export or manual copying is required.
3. Check **Edit → Preferences…**. To open the app at startup, enable **Launch at startup** on the new copy and click **OK**. A managed alias that resolves to this same application is recognized even under its former name. An alias pointing at another copy disables the checkbox. Turn it off in that copy first. If it is missing, inspect the alias in Finder before moving it out of Startup Items. The application never replaces another copy’s alias.
4. **Start Server** still requires a local action. Refresh your client’s tool list to discover [the new UI and file tools and conditional screenshots](native-extensions.md#automation-and-development). [AppleScript](native-extensions.md#applescript) remains available. Script source is saved with the other accepted requests. Keep secrets out of scripts. Both supported protocols identify the server as `ClassicMCP` with display title **Classic MCP**. The default URL, port and private network rules are unchanged. If rolling back to a version older than 0.4.3 after using a custom port, set the port back to **19862** and click **OK** before quitting. Those earlier versions reject an unfamiliar stored port format. The machine name `pink-mac.home.arpa` is intentional because existing certificates and DNS mappings use it. New certificate exports are named `ClassicMCP.pem`. A previously trusted public certificate continues to work with the same installation.

Earlier mutual TLS enrollment files have a fixed binary signature independent of the current name. Their historical reader preserves that signature. Keep those files separate. For the legacy build refer to the [historical notes](legacy-mtls-history.md).

## First launch

1. Copy Classic MCP to a local disk retaining both forks. Expand `ClassicMCP-0.4.9.bin` with StuffIt Expander if necessary. Keep the [previous mTLS app](legacy-mtls-history.md), its `MCP Identity` and unlock code separate. This build uses its own preferences. An existing HTTPS + bearer profile from `9f4cfd7` keeps both protections.
2. Choose **Edit → Preferences…** (Command-comma) to check the URL or change settings. No setup value or certificate is needed for the factory mode.
3. Check that you are on a trusted private network, then click **Start Server** in the foreground status window. It starts immediately with the saved settings. In a local MCP client, select Streamable HTTP and enter the displayed URL, for example `http://192.168.1.42:19862/mcp`. Leave authentication blank for factory settings. Test with `ping`.
4. Choose **Stop Server** to close the connection and listener. The app, log and any open Preferences window stay open. To restart, choose **Start Server** locally. **File → Quit** or Command-Q exits. An OS quit event, such as system shutdown, also exits.

### Preferences

![Native Preferences showing default connection settings while running](classic-preferences.png)

Choose **Stop Server** before editing. Changes are staged. **OK** or Return saves complete settings. **Cancel**, Escape, Command-period, Command-W or the close box discards edits. Stopping the server and explicitly exporting a certificate take effect immediately. Neither OK nor Cancel starts the server.

| Use HTTPS | Require bearer token | How the client connects |
| --- | --- | --- |
| Off | Off | Default. Use the displayed HTTP URL without an Authorization header. All permitted peers have control. |
| Off | On | Use the HTTP URL and a bearer header. An observer can reuse this token. Choose a new one before switching to private work. |
| On | Off | Verify the server and use its HTTPS URL. Every permitted peer can still control it. |
| On | On | Verify the server and include a bearer header on each HTTPS request. |

**Port.** Stop the server. Click **Port** or press Command-P while Preferences is in front. Enter 1–65535 with decimal digits only, without a leading zero. Invalid input disables OK. The draft URL previews the change. Choose **OK**, start the server and update the client’s URL. The app requires the selected address and port and reports a bind error if they are unavailable. It never silently tries another port. Existing profiles load with **19862**. The port setting is separate from the certificate, startup alias and token. Changing it does not require new keys.

The first native HTTPS experiment in `52da78f` used 19862, immediately following 19861 for the two-tool HTTP lab. A source comment calls out separation from the original paired program (19849). No rationale for those exact digits is recorded. The current app uses the selected port for either transport.

**Bearer tokens.** Check **Require bearer token**. **Change** or Tab accepts exactly 32 hexadecimal digits. For example, privately generate a unique value using `openssl rand -hex 16` on a trusted machine. Paste with Command-V or type it. A valid paste clears the classic Clipboard. **New Token** generates a replacement using the app’s provisioned random source and prompts for initial setup if needed. Use **Show** while stopped to read it privately. It is masked on deactivation. Unchecking the option retains the last saved token. Rotate any token used over HTTP. Send `Authorization: Bearer <token>` on **every** request in token mode, including discovery. Never put credentials in a URL. The HTTP option lacks the transport protection required by [RFC 6750 section 5.3](https://www.rfc-editor.org/rfc/rfc6750#section-5.3).

**HTTPS setup**

1. Set the Mac’s date, time and time zone. Select **Use HTTPS** and **Set Up Keys…**. Generate 256 unique random bytes, for example with `openssl rand -hex 256` in a private terminal on a trusted modern computer. Transfer the 512 hex digits privately. Keep them out of chats, shared folders, logging and clipboard managers. Never reuse the value, a password or a sample.
2. Type the digits or use **Edit → Paste**. A paste accepts whitespace and clears the classic Clipboard on success. Choose **Create Keys** or press Return. The app generates this installation’s issuer, server key and certificate on the Mac. Discard all copies of the initial value. Anyone who retained it may be able to reproduce the credentials.
3. Choose **OK**. Reopen Preferences while stopped. **Export Certificate** (Command-E) creates `ClassicMCP.pem` on the Desktop and refuses to overwrite an existing file. It contains only the public CA. Transfer it to the client and [verify the fingerprint](#client-trust) against the local display before trusting it.
4. The server uses TLS 1.3 at `https://pink-mac.home.arpa:19862/mcp`. Point that name at the IP address shown in Preferences. Only the chosen protocol listens. TLS failure never selects HTTP.

**Launch at startup** is opt-in. Space toggles it when no text field is active. The app opens with the server stopped even after an automatic launch.

The [startup code](../native/classic/startup.c) uses the active System Folder’s Startup Items. It creates and resolves a [Finder application alias](https://dev.os9.ca/techpubs/mac/Toolbox/Toolbox-459.html) in Temporary Items, then moves it into place. It checks ownership, catalog IDs, file type and target with a quick [Alias Manager search](https://leopard-adc.pepas.com/documentation/mac/pdf/Files/AliasManager.pdf). Conflicting files, duplicates and unresolved aliases are left alone. Inspection is bounded to 512 entries and 32 KiB per candidate resource fork. Turn startup off before replacing the application.

**Shortcuts.** With Server Status in front, **File → Start Server** or **Stop Server** uses Command-L. Command-L can also stop a running server from Preferences. Command-S does nothing. Command-I shows About. Both About and Clear Log allow the server to keep responding. Return confirms the front dialog, Escape or closing cancels. In Preferences, Command-T switches transport, Command-B toggles bearer authentication, Command-P selects the port, Command-G generates a token, Command-E uses the primary certificate action and Command-R opens replacement setup. Stop the server before changing settings.

### Interface references

The status panel and separate log follow the compact server windows in the user's OS 9 reference. Preferences uses real Window, Control and Menu Manager objects, native checkbox and button definitions, a system font for headings, Geneva for notes and Monaco for exact values. The masked field, rules, labels and default ring use QuickDraw. [Apple’s Appearance Manager guidance](https://dev.os9.ca/techpubs/new/ProgWithAppearanceMgr/Appearance.8.html), [Platinum layout measurements](https://macrewind.com/techpubs/mac-os-8-human-interface-guidelines/control-layout-guidelines/) and [button behavior](https://dev.os9.ca/techpubs/mac/HIGuidelines/HIGuidelines-146.html) informed the implementation. The default and cancel buttons are 58 by 20 pixels with a 12-pixel gap.

Period comparisons included [Finder Preferences](https://vintageapple.org/macbooks/pdf/Mac_OS_9_The_Complete_Reference_2000.pdf#page=99), [Internet Explorer 5 on Mac](https://help.juno.com/support/browser/msie52-start.html) and [Sherlock 2](https://vintageapple.org/macbooks/pdf/Mac_OS_9__Book_2000.pdf#page=193). Classic MCP has few enough settings for four short, labeled groups in one 426 × 388 content area. All fit at 640 × 480. Platform checks used **Mac OS 9.2.1** in QEMU. The earlier Mac OS 8 interface references do not establish Mac OS 8 binary compatibility or theme support.

### Switching applications and using menus

After `activate_app`, the server checks the front process before returning success. A missing application gives a Mac OS error. When a document may still be opening, use `wait_for_window` with an owner, title and timeout.

A mouse click on a menu title can leave Mac OS 9 tracking that menu while other applications cannot respond. Classic MCP declines `click` in the menu bar. Use `get_menu_items`, then `menu_select` for a unique Command shortcut or `key_press` for the appropriate key combination. A menu that is already tracking may require a local Escape. Check the result before retrying a timed-out action.

An installer on physical hardware sometimes accepted a click before its next window or volume appeared. Another read could lose its socket during that transition. After a click, drag, key, typed text, menu command or application event, Classic MCP 0.4.3 and later send the result with `Connection: close`. Clients can use a fresh connection for the next observation. A lost reply leaves the action’s outcome unknown. After a mount or eject command, use [`wait_for_volume`](native-extensions.md#waiting-for-a-volume) before repeating input. For other actions, check `get_window_controls` or `screenshot`. These observations do not establish the cause of a particular disconnect.

`quit_app` and a quit sent by `send_appleevent` acknowledge sending an Apple event. The target can ignore the event, delay exit, or display a modal dialog. Check `wait_for_process` with `state` set to `exited`, `wait_for_dialog` and the screen. A restart-only dialog may require local intervention. There is no force-quit tool.

### Server Status and Request Log

![Running HTTP on the isolated guest](classic-status.png)

The 320 × 86 panel shows **Server Running** with a green lamp or **Server Stopped** with a red lamp. The lamp indicates listener state only. The status window displays the MCP URL as plain text. The two buttons control the log window and listener. Open **Edit → Preferences…** or press Command-comma for connection settings. Edit → Copy or Command-C copies the address while that window is in front. Command-L toggles the listener. There is no session expiry. Individual requests, idle sockets, incomplete uploads and waits remain bounded. Request and error counts restart when you quit.

Classic MCP installs a native menu bar with an Apple menu, File, Edit and Window. Mac OS supplies Help and the Application menu. [AppendResMenu](https://macrewind.com/techpubs/mac-toolbox/appendresmenu/) populates the Apple menu with this Mac's Apple Menu Items. The earlier build inserted only three application menus and omitted the Apple menu. The OS 9 desktop still draws the actual list of running apps. An MCP menu query may return blank labels for dynamically drawn Apple Menu Items. To verify them, open the Apple menu locally, launch Calculator and quit it. With SimpleText also open, switch between Finder, Classic MCP and SimpleText using the menu at the right edge.

![Client IP, method or tool, result and log controls](classic-log.png)

* Start Server leaves a closed log hidden and an open log open. **Hide Log**, the close box and Command-W hide it while logging continues. Use **Show Log** or Window → Request Log (Command-2). Command-1 selects Server Status.
* Each row shows local time, the peer IPv4 address from Open Transport, the MCP method or exact tool name, and the outcome. A proxy or QEMU forwarding may affect the peer address. Widen the window to see request size in bytes. A dash indicates no length was available.
* **Running** becomes **OK** or **Error** when an accepted operation finishes. Errors from a valid tool call retain the request. Invalid, denied and failed exchanges record diagnostic metadata without a request body. Older 0.4.0 rows may have different outcomes or lack a body. The client can send multiple requests on one connection.
* Scroll or use the arrow keys, Page Up, Page Down and Home. End resumes following new requests. **Clear Log** or Command-K asks before clearing all completed entries and saved bodies. A running request and the current counters remain. Quit keeps completed entries.

![The accepted request for a file that does not exist](classic-detail.png)

Classic MCP automatically saves each accepted incoming JSON-RPC body, up to the existing 49,152-byte protocol limit, starting with the first request. This applies on a fresh install and on upgrade regardless of the old checkbox. The journal has no automatic expiry. **Clear Log** asks for confirmation and clears completed records. Quit keeps them. It does not erase the Clipboard, backups or unallocated disk space.

**Privacy.** The journal contains unencrypted text and can include paths, uploads, typed input, clipboard contents and credentials supplied as application data. HTTP headers, rejected or malformed bodies, successful response data and the server's key material stay out of the log. If the configured bearer token appears literally in the body, the disk copy masks that exact string with asterisks. No general secret filtering is applied to user data. Protect the disk and restrict who can control the desktop.

Double-click an entry, or select it and choose **View Request** or Return. Scroll within a page using the scroll bar, arrow keys, Page Up, Page Down, Home and End. **Previous** and **Next** or the left and right arrow keys change pages. The Mac Roman view substitutes `?` for unsupported characters. Drag to select or press Command-A to select that page. Command-C copies the selection, or the full request with nothing selected. **Copy All** copies the entire saved request to the classic TEXT scrap, including original UTF-8 and line endings. The destination application may have its own encoding and length limits. Close with Command-W or Escape.

### Inspect a failure

![A missing file in Request Detail](classic-error.png)

Double-click a failed row to see the diagnostic. **Copy Error** copies only that text. A tool failure shows the exact text sent with `isError`, including the Mac OS error number when available. Choose **Request** or press the right arrow for the original accepted body. **Copy All** copies the body. Choose **Error** from the first body page or press the left arrow to return.

JSON-RPC failures show the numeric code, message and HTTP status. Invalid requests, denials and failed exchanges retain only the time, peer, recognized operation and a server-generated explanation. A failed TLS handshake has no HTTP status. A read timeout, a window wait timeout and a connection lost before a complete reply are different events. A local write to the connection does not prove the client received a reply. Earlier log rows may lack diagnostics or bodies. The app never invents missing details.

**Storage and performance.** The [journal](../native/classic/journal.c) uses invisible `MCP TLS Log Index` and `MCP TLS Bodies N` files in the active local Preferences folder. The [storage adapter](../native/classic/journal_mac.c) checks for a local volume, file type, creator, alias flag and file header. The MCP file tools reserve those names. Anyone who can control the desktop may still see the log. Protect the computer and the volume accordingly.

The [index cache](../native/classic/activity.c) holds 64 rows (1,792 bytes) and one in-progress record. A single fixed 48 KiB staging buffer preserves the body while the parser works in place. Request Detail displays one 2 KiB page at a time. Copy All temporarily allocates up to one full request. No background log scan is needed at launch. Each entry costs 28 index bytes plus the saved body length and up to 319 diagnostic bytes. The previously reserved 16-bit index field holds the diagnostic length. Error text precedes any saved body, keeping the old body offset calculation valid. Body files roll over before the classic signed 32-bit file offset limit. The same limit permits about 76 million index entries. There is no automatic eviction.

Monitor free space. **Log error** in Server Status indicates a recording or retrieval failure. For example, `-34` means the log is full or the disk ran out of space. The server continues to respond and a failed append can leave a gap. Free space or clear the log, then check the next entry. A log error stays visible until Clear Log succeeds or the app reopens the files successfully. If corruption or a file conflict prevents opening the journal, quit and check the volume before moving those files aside. Keep any saved copy private.

The journal can recover a partial last index write or a single invalid final row, including a body that ended early. Recovery validates the previous row and body length before trimming. An incomplete final request can be lost. A checksum-valid future tool number is displayed as **Unknown tool**. A confirmed **Clear Log** can reset damaged rows after validating file ownership and headers. It cannot repair a foreign file or invalid file header. Older applications may reject newer tool numbers in the index. For a rollback, keep a private backup and move the log files aside while stopped if the older app cannot read them.

## Client trust

Keep all clients and the Mac on the same trusted private subnet. Never publish the port, configure router forwarding or use a public tunnel. There is no discovery service, UPnP mapping or alternate listener.

1. Compare the **certificate** SHA-256 fingerprint to both lines in the Mac's local Preferences window. Ignore colons and case. A hash of the text file itself will differ. Reject any mismatch, including when the file arrived via a trusted share. The commands below use [OpenSSL x509](https://docs.openssl.org/3.0/man1/openssl-x509/) or Node 22. Run one from the directory containing the exported PEM.
2. Give the verified file to the individual client. Keep TLS validation on. A CA trusted by a whole OS or process can affect other connections too. Prefer an isolated client profile and protect the PEM from substitution.
3. Map `pink-mac.home.arpa` to the IP displayed by Classic MCP in private DNS, or add a hosts entry on the client. For example, `192.168.1.42 pink-mac.home.arpa`. On macOS and Linux the file is `/etc/hosts`. On Windows it is `%SystemRoot%\System32\drivers\etc\hosts`. Use the real current address. Keep the URL `https://pink-mac.home.arpa:19862/mcp`. The certificate identifies this DNS name. TLS clients should use it even when the address changes. The name uses the [private home namespace](https://www.rfc-editor.org/rfc/rfc8375.html).
4. Enable certificate verification and use the same DNS name in the URL. If **Require bearer token** is checked, set the Authorization header on every request. With that option off, omit Authorization entirely. Unexpected, duplicated or malformed credentials fail.

```sh
# macOS or Linux with OpenSSL
openssl x509 -in ClassicMCP.pem -noout -fingerprint -sha256

# Windows PowerShell, macOS or Linux with Node 22
node -e "console.log(new (require('node:crypto').X509Certificate)(require('node:fs').readFileSync('ClassicMCP.pem')).fingerprint256)"
```

### Connection examples

These are **local client** examples. A cloud-only connector cannot reach a private LAN address. The guest accepts native clients without an Origin header. Avoid browser connectors or public forwarding. MCP traffic can stay local while a client still sends results to its model provider. Consider what is visible on the Mac before giving an agent control.

For the factory mode, substitute the actual HTTP URL in either client. In the Claude Code JSON below remove the `headers` property and the preceding comma. In the Codex command omit `--bearer-token-env-var CLASSIC_MCP_TOKEN`. No CA variables are needed for HTTP. In HTTPS mode without a token, keep CA trust and omit the token options. When connecting over HTTP with a token, use a disposable secret appropriate for an isolated lab.

```sh
# Example only. These commands would register the server in the chosen client.
claude mcp add --transport http classic http://192.168.1.42:19862/mcp
codex mcp add classic --url http://192.168.1.42:19862/mcp
```

The following examples use **HTTPS with a token**.

**Claude Code.** The [MCP configuration guide](https://code.claude.com/docs/en/mcp) covers HTTP servers, header values and environment expansion. For [custom CA trust](https://code.claude.com/docs/en/network-config) set `NODE_EXTRA_CA_CERTS` before launching the client. Supply `CLASSIC_MCP_TOKEN` via a private prompt or password manager in that same environment. The following configuration uses an environment reference to keep the secret out of the JSON file. Review the trust of the project and tools before enabling them.

```json
{
  "mcpServers": {
    "classic": {
      "type": "http",
      "url": "https://pink-mac.home.arpa:19862/mcp",
      "headers": { "Authorization": "Bearer ${CLASSIC_MCP_TOKEN}" }
    }
  }
}
```

**Codex CLI.** The [MCP configuration reference](https://developers.openai.com/codex/mcp/) documents `bearer_token_env_var`. The [Codex HTTP client source](https://github.com/openai/codex/blob/main/codex-rs/http-client/src/custom_ca.rs) supports `CODEX_CA_CERTIFICATE` for PEM trust. Check that the installed version's MCP transport honors the variable before relying on this example. If certificate validation fails, stop and check the name, CA and client support. Avoid disabling validation.

```sh
# macOS / Linux example, for a future local client shell
export NODE_EXTRA_CA_CERTS="$PWD/ClassicMCP.pem"   # Claude Code or Node
export CODEX_CA_CERTIFICATE="$PWD/ClassicMCP.pem"  # Codex
# Load CLASSIC_MCP_TOKEN privately first. This command registers a server.
codex mcp add classic --url https://pink-mac.home.arpa:19862/mcp --bearer-token-env-var CLASSIC_MCP_TOKEN
```

```powershell
# Windows PowerShell environment for the chosen client
$env:NODE_EXTRA_CA_CERTS = (Resolve-Path .\ClassicMCP.pem).Path
$env:CODEX_CA_CERTIFICATE = (Resolve-Path .\ClassicMCP.pem).Path
```

The optional one-shot diagnostic client supports four explicit modes. For example, run `node tools/classic-mcp.mjs check 192.168.1.42 http` for a new installation. Replace the IP and final argument to match the Mac. Select `http-bearer`, `https` or `https-bearer` as appropriate. Supply `CLASSIC_MCP_CA_FILE` for HTTPS and `CLASSIC_MCP_TOKEN` privately for bearer mode. For a custom port prefix the command with `CLASSIC_MCP_PORT=60443` (substitute the saved port). Omitting the mode outside QEMU retains the previous diagnostic default of `https-bearer`. It never retries under a different security policy.

### DHCP and local scope

While connected, call [`get_network_info`](native-extensions.md#network-information) with `{}` to see the active IPv4 address, MAC address, router, primary DNS and DHCP status. The call reads local settings. Use `ping` to verify that the MCP server is responding.

The app uses [Open Transport interface settings](https://dev.os9.ca/techpubs/mac/OpenTransport/OpenTransport-140.html) to bind one [private IPv4](https://www.rfc-editor.org/rfc/rfc1918#section-3) address on the selected TCP port (default 19862). It allows peers in the connected subnet, restricted further to the same /24. A missing or malformed netmask, public address, self, subnet broadcast or network address fails closed. The server rejects Origin headers, unexpected Host values and common proxy forwarding headers. An HTTP Host must match the bound address or the fixed server name with the exact port. Clients may omit only the standard port for the selected scheme (HTTP 80 or HTTPS 443). See the [MCP Streamable HTTP security considerations](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports). Local networks and IP filters alone do not establish client identity.

While running, Classic MCP checks the interface about once a second and before authorizing requests. An address change, netmask change or lookup failure stops the server. Check that you trust the new network before choosing **Start Server** locally. If the address was temporarily unavailable when Classic MCP stopped, open Preferences to read the new address. The status URL updates on Start. Update an HTTP client’s IP URL or update the HTTPS name in private DNS or the client’s hosts file. The certificate and token can stay the same. This prototype has a single fixed DNS name. It cannot distinguish trusted devices from other machines on the same LAN, or reliably identify a forwarding device that rewrites source addresses. Never forward this port.

## Storage and recovery

* There is no verified system CSPRNG on this test installation. The [Mbed TLS provisioning guidance](https://mbed-tls.readthedocs.io/en/latest/kb/how-to/how_to_integrate_nv_seed/) describes the need for unique initial random data. This build supplies two 128-byte entropy polls from a 256-byte CSPRNG input. A simple diversity check rejects obvious placeholders but cannot certify randomness.
* The Mbed TLS HMAC DRBG generates a fresh successor on each initialization of an existing identity. The app stages the record, checks it, renames or exchanges the file, flushes and reads it back before permitting TLS traffic. There is no clock or Toolbox random fallback. The entropy callback fails closed if asked for more bytes. A future DRBG reseed requiring additional randomness can require a local restart. Restarting from saved state adds no new independent entropy.
* `System Folder:Preferences:MCP TLS Server` stores selected modes and, when provisioned, the server’s P-256 key, public certificates, bearer token and successor seed **in clear on the local disk**. The checksum catches corruption. It cannot protect against a malicious writer. The issuer private key is discarded after signing. The app exports only a public certificate. Direct tool paths to the internal state are blocked. Classic Mac OS has no isolation from other software or a person with full desktop access. Trust all operators and software on this Mac.
* Do not clone the record or restore an old one. If the initial value, disk, key or successor seed may have leaked, retire the whole installation identity. If only the bearer leaked, stop the server and use **New Token**, then OK. Certificates last 365 days. Preferences shows the expiry date in UTC. For routine renewal, stop the server, open Preferences, choose **Replace Keys…** and repeat key setup with fresh private random input. **Cancel** restores the saved identity. **OK** commits the new identity with the current options. Move a previous Desktop export aside, export the new public CA, remove old client trust and verify the new fingerprint independently. Never reuse a seed. If the whole profile was compromised, replace the bearer token as well.
* Error -202 indicates a storage, integrity or save problem. Check the local Preferences folder and available space. For an invalid clock (-204), an expired certificate (-206) or one that is not yet valid (-207), correct Date & Time and time zone on the Mac and choose **Retry Clock** in Preferences. An expired certificate can be replaced there while the listener stays stopped. An invalid chain (-205) requires checking the saved identity. Verification remains mandatory and the app never falls back to HTTP. A connection failure can also mean the server is stopped, the subnet differs, the port is busy or the client doesn't support the required TLS settings. Five rejected credentials in quick succession trigger a three-second pause. HTTP 401 in token mode requires a valid bearer and HTTP 429 calls for waiting before retrying.

## Reproduce the QEMU test

Run the [native build and host checks](../README.md#build-from-source) first. The UI suite uses Node 22, QEMU with `qemu-system-ppc` and `qemu-img`, jq, hfsutils and a local OpenSSL development installation. Set `OPENSSL_PREFIX` if the OpenSSL prefix differs from `/opt/homebrew/opt/openssl`. These are host test tools.

Use a powered-off, self-contained copy of a bootable Mac OS 9.2.1 disk that you are authorized to use. The full flow assumes an English guest with a writable boot disk named **Untitled**, Finder 9.2, the AppleScript extension and SimpleText installed, default desktop and window positions, no existing launch alias, no live credentials and no `MCPLab42` test folder. It writes disposable test files, clears the guest log and changes the guest Clipboard and preferences. Do not use a personal working image. For example, to create a fresh standalone clone from a known qcow2 image, provide its absolute path as `SOURCE_DISK` and run the following once.

```sh
test ! -e scratch/os9.qcow2 &&
  qemu-img convert -f qcow2 -O qcow2 "$SOURCE_DISK" scratch/os9.qcow2 &&
  chmod 400 scratch/os9.qcow2
```

The [launcher](../tools/classic-qemu.sh) rejects a writable clone, symlink, backing chain or external data file. A disposable overlay persists across the three boots. Only the application and a checksum-pinned previous MacBinary are on the guest CD. The lab uses restricted user networking, no shares, a local QMP socket and two loopback forwards (19862 and 60443). Neither a host MCP service nor a client configuration change is needed.

### Terminal 1

Supply the original 0.4.8 MacBinary (SHA-256 `504419da4f40221224770aa31facb55bcb6adb5a1f7be24e51502d71dd2eac6b`). Keep the launcher running until the last shutdown.

```sh
export CLASSIC_MCP_PREVIOUS=/absolute/path/to/ClassicMCP-0.4.8.bin
tools/classic-qemu.sh suite
```

### Terminal 2

Use the following first two commands to inspect the headless guest. If Disk First Aid shows a completed check, send `node tools/native-qmp.mjs return`. Wait for Finder to finish opening and leave its windows in place. Check the guest before each new phase. Do not take screenshots while setup values are being entered.

```sh
export NATIVE_CLASSIC=1
node tools/native-qmp.mjs status screen
# Inspect scratch/classic/check.png, then run from the ready Finder desktop.
tools/classic-suite.sh first
```

The [suite](../tools/classic-suite.sh) checks the forward destinations before driving the guest. It runs the earlier app, reads the same journal with this build, copies the new app to the local disk, checks both forks and the bundle flag, and records `scratch/classic/finder-large.png`. Inspect the Finder icon visually. It tests invalid ports and Cancel, log visibility, capture and errors, the HTTP workflows and bearer rejection. The workflow uses a synthetic SimpleText document, reads its save prompt, cancels by label and compares data and resource forks after a targeted edit. It checks the app’s SIZE and version resources and decodes three PNG formats. The inventory tests compare the active folders with `list_folder`, check the Geneva and Hoefler Text families and add inert text fixtures only in the guest’s disabled Extensions and Control Panels folders. The scripting tests use synthetic calculations, controlled failures and a Finder version query. A local Stop during a bounded loop must disconnect the client before restart. It types fresh random setup input privately and stores a synthetic token only in the disposable lab profile on the host. The test reuses this throwaway token across modes. Rotate tokens exposed to HTTP on a real Mac.

When the first phase **finishes**, read the two public fingerprint lines from the guest Preferences in `scratch/classic/check.png`. Set `FP` to those 64 lowercase hexadecimal digits in order. The [certificate checker](../tests/classic_public_ca.c) deliberately fails the initial untrusted TLS handshake, saves the public root only on a match and sends no MCP data before verification. All subsequent TLS requests validate the server name and chain.

```sh
tools/classic-suite.sh trust "$FP"
# Wait for the next boot to reach Server Stopped through Startup Items.
tools/classic-suite.sh second
# Wait for Finder alone on the third boot, on the new subnet.
tools/classic-suite.sh third
```

The trust phase repeats the workflows over HTTPS with and without a bearer token. It enables startup and checks that only the custom port responds. The second boot verifies the alias, saved settings and copied URL, then disables startup. On the third boot verify that Finder is frontmost and Classic MCP is absent. The test starts the local copy manually after the IP change and checks the original trust, bearer, port and absence of the alias. It then switches the guest to HTTP at the default port, checks that the token is still required, turns it off and verifies the copied address. The first phase also saves the two synthetic documentation windows under `scratch/classic/guest-*.png`. Normal shutdown removes the temporary overlay, fixture token, CD and CA. Check that `scratch/classic/live` and `scratch/classic/lab.sock` are gone.

For a single-boot smoke test without the previous binary, run `tools/classic-qemu.sh 2`. In the second terminal set `NATIVE_CLASSIC=1` as above, wait for Finder, then run the following with fresh guest settings.

```sh
export CLASSIC_MCP_LAB_MODE=http
node tools/native-qmp.mjs close-windows select-cd open select-classic open
node tools/classic-boundary.mjs closed
node tools/native-qmp.mjs toggle-server
node tools/classic-sdk.mjs
node tools/classic-boundary.mjs live
node tools/classic-ui-test.mjs --workflow
node tools/native-qmp.mjs status-window quit-app
node tools/classic-boundary.mjs closed
node tools/native-qmp.mjs power-key return
```

To focus on inventory, substitute `node tools/classic-ui-test.mjs --inventory` for the `--workflow` line. The script also runs the baseline UI checks and needs an English guest with the stock TCP/IP panel, AppleScript, Standard Additions, Geneva and Hoefler Text. It runs only through the disposable lab profile.

### Exercise HTTPS recovery

Use a fresh `tools/classic-qemu.sh clock` run. The overlay boots with three emulated dates. No host clock setting changes. In a second terminal use `export NATIVE_CLASSIC=1 CLASSIC_MCP_LAB_MODE=http CLASSIC_MCP_PORT=19862` and `q() { node tools/native-qmp.mjs "$@"; }`. Wait for the Finder on each boot. On the first boot dismiss the completed disk check if present. Inspect `scratch/classic/check.png` after each screen command.

1. In 2024, run `q close-windows select-cd open select-classic open preferences toggle-https export-certificate setup-keys close-preferences preferences screen`. Confirm expiry in 2025. Use `q cancel-preferences status-window quit-app power-key return` to reboot.
2. In 2015, run `q close-windows select-cd open select-classic open toggle-server preferences export-certificate screen`. Expect an invalid clock and a disabled server. Check `node tools/classic-boundary.mjs closed`, then reboot the same way.
3. With the current clock, repeat the launch and closed check. Expect expiry. Run `q replace-certificate setup-keys cancel-preferences toggle-server preferences screen` and verify cancellation restored the old expiry and the listener is still closed.
4. Run `q replace-certificate setup-keys close-preferences status-window quit-app select-classic open preferences export-certificate screen`. The relaunched app must show a new expiration and fingerprint and remain stopped. Run `tools/classic-suite.sh clock-trust FINGERPRINT` using the 64 digits from that display. This checks the public root, requests the tool list over verified HTTPS, checks the exported certificate, and shuts the lab down.

### Test a live eject and remount

Use a separate boot with `tools/classic-qemu.sh volume` in terminal 1. This attaches a second, disposable read-only HFS CD called **Volume Fixture**. Use the same clean Finder desktop as above, with no other items starting with “Volume”. For all four modes, start with Finder ready in terminal 2 and use the two commands below. Wait for the first command to finish. Read the new public fingerprint from the two lines in `scratch/classic/check.png` as above and set `FP` before the second command. The second phase shuts the guest down.

```sh
tools/classic-suite.sh volume
# Set FP to this guest's 64 hex digits after checking its public fingerprint.
tools/classic-suite.sh volume-trust "$FP"
```

The [test](../tools/classic-volume-test.mjs) starts each MCP wait before driving Finder's Put Away command or closing the emulated CD tray. It verifies both transitions against `get_volumes`, then checks that stopping locally interrupts a pending wait and the server can start again. The test uses the new app, one loopback forward and the scratch boot disk. Each mode also runs the usual SDK, security and full tool workflow checks.

For a quick default-HTTP run, use the single-boot smoke commands above with `tools/classic-qemu.sh volume` in terminal 1. In terminal 2, substitute `node tools/classic-volume-test.mjs` for `node tools/classic-ui-test.mjs --workflow`.

## Verification for 0.4.9

The key-free `ClassicMCP-0.4.9.bin` is 734,720 bytes. Its data fork is 721,884 bytes and its resource fork is 12,589 bytes. SHA-256 `d06d1a2c67a7df22bcf367d57606861e425ec39bf4cc1b21d81545ab0cd205fc`.

- **Host checks.** The [sanitizer suite](../tests/secure_unit.c) verified 57 published tools and 110 invalid calls. The log test cycled through 10,000 exchanges, including retired tool IDs. Simulated interruptions included a partial index row, an unindexed body, a short body, a damaged last entry and an orphaned rollover. Two damaged rows required explicit Clear Log. The paired compatibility suite, 15 Python tests and MacBinary icon and fork checks passed.
- **Mac OS 9.2.1 in isolated QEMU.** The SDK discovered and successfully called all 57 tools in each of four modes. The [UI workflow](../tools/classic-ui-test.mjs) checked the foreground snapshot including a SimpleText save prompt, guarded failures, checkbox values, PNG dimensions at different width caps and matching screen waits. Heap readings before and after 144 pings matched within each run. These checks do not measure G3 performance or long-term memory use.
- **Files and log.** On 0.4.8 a MacBinary overwrite changed both forks but left the original type, creator and flags. The same test now verifies the new metadata, both downloaded forks, file ID and raw overwrite. The [log workflow](../tools/classic-log-test.mjs) read the old journal, inspected a 49,152-byte body across 24 pages, verified diagnostics after relaunch and checked denied requests. About and Clear Log responded to live MCP calls and dismissed via mouse. Command-S left the server running.
- **HTTPS recovery.** A separate [three-date run](#exercise-https-recovery) generated an identity in 2024. A 2015 clock and a later expired certificate each kept the listener closed. Cancelling a replacement restored the expired profile. A saved replacement survived relaunch. After an independent fingerprint comparison the SDK connected over verified HTTPS and the public export matched. The final build shortened the setup instructions after this run.
- **Startup and network changes.** On the next boot the Startup Items alias opened the app with the listener stopped. The HTTPS port, bearer token and trust persisted. The third boot used a different restricted subnet and verified removal of the alias, HTTPS on the custom port and an explicit switch back to the default port. The four-mode run used the final MacBinary. No physical Mac was involved.

## Verification for 0.4.8

The key-free `ClassicMCP-0.4.8.bin` is 729,856 bytes. Its data fork is 717,128 bytes and its resource fork is 12,522 bytes. SHA-256 `504419da4f40221224770aa31facb55bcb6adb5a1f7be24e51502d71dd2eac6b`.

- **Host automation.** The [native sanitizer suite](../tests/secure_unit.c) checked all 58 schemas and 101 invalid argument cases, including a large unsigned integer that would otherwise wrap to resource ID −1. The [resource and editing tests](../tests/classic_resource_map.c) cover 85 truncated lengths, 13 invalid offsets or counts, signed IDs, paging, names, overlapping text matches and the 32 KiB boundary. The 10,000-request journal test, earlier 38-tool and 30-tool suites, 15 Python tests and MacBinary icon and fork checks passed.
- **Mac OS 9.2.1 in isolated QEMU.** The [client workflow](../tools/classic-ui-test.mjs) invoked all 58 tools over HTTP and HTTPS, with and without bearer authentication. The stock SDK's tool list matched the README. Each bearer mode refused all 12 new calls without a token. Untrusted certificates and an incorrect server name failed verification.
- **Automation.** SimpleText showed a save prompt instead of exiting. The client read the document name in the message, clicked Cancel by label, saved and confirmed exit. The tests also exercised foreground guards, enabled and disabled menu commands, file stability, a live window change during a pending screen wait, timeouts and cancellation by Stop Server.
- **Screenshots.** The guest tests decoded RGB, 1-bit monochrome and indexed PNGs and checked the signature path with changed and unchanged pixels. The first HTTP status window sample used 4,389 bytes in RGB, 3,353 in indexed color and 1,069 in monochrome, before base64. The unchanged region returned zero PNG bytes. Sizes depend on the screen content. Free application heap before and after 144 pings was 1,193 KiB in both HTTP modes and 1,167 KiB in both HTTPS modes. Those samples do not measure peak memory or physical Mac performance.
- **Files.** The reader retrieved the app's actual icon family byte for byte and decoded its version and SIZE records. Tests distinguished changes in the data and resource forks, including equal-length differences. A staged Mac Roman edit preserved the resource fork, and missing or ambiguous search text left the file intact.
- **Upgrade and restart.** The [three-boot suite](../tools/classic-suite.sh) read the 0.4.7 request journal, checked the startup alias with the listener stopped, retained HTTPS trust, token and custom port on a new guest subnet and verified the token remained required after switching to HTTP. The disposable overlay was removed at shutdown. No physical Mac was used for this release.

One earlier HTTP run with a bearer token lost its connection during a chunked upload. No partial file appeared at the destination. The workflow passed on a fresh fixture, followed by eight successful 65,539-byte transfers with offset rejection and exact readback. A clean three-boot run then passed all four workflows without a retry. The cause of the earlier reset is unknown.

## Verification for 0.4.7

The key-free `ClassicMCP-0.4.7.bin` is 707,712 bytes. Its data fork is 694,929 bytes and its resource fork is 12,522 bytes. SHA-256 `cb07d7498b23668098a4e1008fb8a77ab2f538f0f0aecb7e6db933f222aacdee`.

- **Host automation.** The [native sanitizer suite](../tests/secure_unit.c) passed 28 inventory cases, 13 version-record checks, all 46 schemas and 70 invalid-argument cases, including 17 new inventory cases. It checked lazy detail reads, partial metadata errors, paging, exact filters and the 10,000-request journal cycle. The 38-tool secure build, 30-tool kit, 15 Python tests, bind and MacBinary resource checks also passed.
- **Mac OS 9.2.1 in restricted QEMU.** The [MCP client workflow](../tools/classic-ui-test.mjs) invoked all 46 tools over HTTP and HTTPS with and without bearer authentication. Before adding test files, the guest had 141 top-level extension files, 33 control panel files, 11 scripting additions and 33 registered font families. The three active file listings matched the independently paged folder catalogs. Both Hoefler Text families resolved to the same suitcase. The tests also checked TCP/IP, AppleScript, Standard Additions, Geneva, positive process identification, missing entries, invalid requests and disabled files with accented names and no resource fork.
- **Memory and access.** Free application heap in KiB before and after the inventory walks was 1,154 → 1,154 in both HTTP modes, 1,128 → 1,128 in HTTPS with a token and 1,127 → 1,127 in HTTPS without one. These samples measure retained heap at KiB granularity. Peak memory and physical Mac performance remain unmeasured. Both token modes rejected unauthenticated calls to all four new tools.
- **Upgrade and restart.** The [three-boot suite](../tools/classic-suite.sh) read the 0.4.6 journal and added entries in 0.4.7. It checked the copied application’s forks, public certificate fingerprint, startup alias, explicit Start, custom port across restart and certificate and token reuse on a different guest subnet. The disposable QEMU overlay shut down and was removed. No physical Mac was used for this release.

## Verification for 0.4.6

The key-free `ClassicMCP-0.4.6.bin` is 699,136 bytes. The data fork is 686,379 bytes and the resource fork is 12,522 bytes. SHA-256 `0f7eca0be8a56585169bd8af5ba00a58c9aa1129a20dfe6b611150998b6ccca2`.

- **Host automation.** The [sanitizer tests](../tests/secure_unit.c) covered 42 schemas, 53 invalid argument cases, rejection of an 8,193-byte source, a two-page synthetic dictionary, all 150 shorter lengths of that resource, trailing data and an oversized input. The journal test cycled through every tool name over 10,000 requests. The separate 38-tool secure build, 30-tool kit, 15 Python tests, packaging, port and bind checks passed.
- **Restricted QEMU on Mac OS 9.2.1.** The [SDK workflow](../tools/classic-ui-test.mjs) invoked all 42 tools over HTTP and HTTPS with and without a bearer token. It checked arithmetic, a Mac Roman list, no result, a Finder version event, compile error `-2741`, a custom runtime error `-1234`, cooperative timeout `-1712`, 8,192-byte input, oversized output and recovery. Finder provided 26 commands and 94 classes in two pages. The test covered missing apps and an application without a dictionary. The tests sample free application heap before and after repeated calls. Peak allocation was not measured.
- **Controls and logging.** The [UI regression](../tools/classic-log-test.mjs) checked the accepted source, a diagnostic with stage and number only, disconnect on local Stop during a finite loop and a successful calculation after starting again. Bearer mode rejected invalid credentials for both tools. The lab verified certificate trust against the displayed fingerprint. The 0.4.5 journal was readable after upgrade. Two further boots confirmed the startup alias, saved port and certificate trust on a changed subnet. Finder needed a second shutdown confirmation during the second boot. The QMP harness now waits two seconds for its dialog, and the third boot shut down normally.
- **Missing component.** In a separate disposable two-boot overlay, we moved the AppleScript extension out of Extensions before shutdown. On the next boot this same package opened, listed all 42 tools and returned the missing-extension diagnostic on three consecutive script requests. Finder dictionary lookup and ping succeeded. We restored the extension in the overlay before discarding it. This check is separate from the automated suite.
- **Live media.** The [second suite](../tools/classic-volume-test.mjs) repeated the 42-tool workflow in each of the four modes, for eight complete workflows across the two suites. The guest detected four ejections in 750 ms each and four reinserts in 3–4 seconds. Local Stop interrupted the pending wait in every mode. Across all eight scripting checks, seven heap samples were unchanged and one decreased by 1 KiB. Both labs closed with no overlay left behind.
- **Scope.** All scripting tests ran inside disposable guests. No physical Mac, third-party scripting additions, non-yielding calls or dynamic-only dictionaries were tested.

## Verification for 0.4.5

The key-free `ClassicMCP-0.4.5.bin` is 686,336 bytes. The data fork is 673,551 bytes and the resource fork is 12,522 bytes. SHA-256 `c15149369d43a3edca5904860b57f6d6bdbb32c6d6726dc5cca09e3ee6a9c787`.

- **Host automation.** The sanitizer build tested nine network cases and rejected two invalid network arguments. Cases include absent hardware data, an unconfirmed interface, manual addressing, a primary resolver that differs from DHCP, malformed options and a 63-address DHCP list. The binding tests checked rejection after stop or an address or mask change.
- **Restricted QEMU guest.** On Mac OS 9.2.1 the official TypeScript SDK exercised 40 tools in each of HTTP and HTTPS with and without a bearer token. The [boundary checks](../tools/classic-boundary.mjs) compared `get_network_info` with the emulated Ethernet adapter reported through QMP, verified the address and DHCP server on both test subnets and rejected a supplied host argument. The TCP/IP control panel agreed that DHCP supplied neither a router nor a DNS server. Restricted [libslirp omits these options](https://raw.githubusercontent.com/utmapp/libslirp/master/src/bootp.c#L253-L267). The three boots also verified the saved 0.4.4 journal, startup alias, custom port and return to the default port.
- **Manual TCP/IP check.** Before finalizing the primary DNS label, we selected **Manually** in the TCP/IP control panel of a disposable guest. Saving the change stopped the server. After a local start, 16 consecutive reads returned the configured router and first of two manually entered DNS servers. DHCP was false and no earlier DHCP server address remained. The snapshot was discarded. No physical Mac was changed or tested for this release.

## Verification for 0.4.4

The key-free `ClassicMCP-0.4.4.bin` is 686,208 bytes. The data fork is 673,417 bytes and the resource fork is 12,522 bytes. SHA-256 `10259de8563ef842e8b7c0283c7d99c2b98fcf7c643e05f50a6789e60197c32e`.

- **Host tests.** AddressSanitizer and UndefinedBehaviorSanitizer ran the native waiter against a simulated File Manager and clock. Twelve cases cover online and offline disks, insert, eject, deadline checks, tick rollover, early event wakeups, errors, ambiguous changes and local cancellation. Nineteen invalid volume inputs were rejected, including an oversized list and a name outside Mac Roman. The catalog check pins earlier journal tool numbers.
- **Mac OS 9.2.1 in QEMU.** The official TypeScript MCP client exercised all 39 tools over HTTP and HTTPS, each with and without a bearer token. The volume workflow checked a 31-character Mac Roman label, a 128-name baseline, immediate success, timeout, Stop Server during a wait and a successful restart. Finder ejected a read-only HFS CD during a named wait. QEMU reinserted the CD during a wait using the remaining volume names. Both waits used their default deadline. Independent `get_volumes` calls confirmed each state.

| Mode | Observed unmount | Observed mount |
| --- | ---: | ---: |
| HTTP | 750 ms | 4500 ms |
| HTTP + bearer | 750 ms | 3000 ms |
| HTTPS | 750 ms | 3750 ms |
| HTTPS + bearer | 750 ms | 4516 ms |

Elapsed times are guest measurements and include the test driver's 600 ms delay before it initiates each change. Timing on physical hardware may differ.

The three-boot regression used the preceding test build before the volume default changed from three seconds to ten. It verified an upgrade from 0.4.3 with a saved request, both application forks, startup settings, port and IP changes, the HTTP and HTTPS workflows and clean shutdown. The final package ran the separate one-boot volume suite above. No physical machine was used for this release.

## Verification for 0.4.3

| Check | Result in the isolated lab |
| --- | --- |
| Packaging | Both native-size Bondi Blue sources have exact RGB and alpha in the rich icon family. The MacBinary has the original data fork, a valid CRC, the bundle flag, creator, FREF and both indexed icon suites. The guest Finder showed the large and small icons and the Application menu used the small icon. |
| Host | Sanitizer builds checked routing, schema validation, framing and revocation. The log tests exercised 10,000 exchanges, a 64-row cache, simulated disk failures, redaction and recovery. A stubbed Open Transport provider refused a bind, returned incorrect addresses or ports and simulated an address change. The portable codec tests and all 15 historical Python unit tests passed. |
| Guest | The official TypeScript client discovered 38 names. The workflow called all 38 successfully in each of HTTP, HTTP with bearer, HTTPS and HTTPS with bearer on Mac OS 9.2.1. Negative cases included wrong Host, Origin, alternate transport, missing or malformed credentials in protected modes, wrong TLS name and untrusted CA. |
| UI | Each mode exercised 12 immediate front-process and menu checks, the blocked menu-bar click, a single click followed by a fresh connection, an unsaved SimpleText quit prompt, cancel, save and verified exit. The reported free heap was unchanged across 144 pings per mode. These samples do not measure peak use. |
| Storage | A saved 0.4.2 body survived upgrade. The log retained a body across 145 further requests and relaunch. Copy All returned a 22,025-byte upload request. All 24 pages of a 49,152-byte body matched. Tests checked error -43, invalid parameters, timeout, rejection and clear. Transfer tests checked both MacBinary forks, refused replacement, and reconstructed 65,539 bytes across three chunks with a wrong-offset rejection. |
| Preferences | Empty, 0, 80a and 65536 inputs failed. Cancel preserved 19862. The guest saved 60443, closed the previous listener and restarted through a Finder alias with the listener stopped. A third boot used another private address, the existing CA and token, and no startup alias. Returning to port 19862 restored the default URL. |

The bind error and live address change are host fixtures. The guest address changes between boots. Screen captures come from a disposable guest. This version has not been tested on a physical iMac, with a restart-only installer, or through the desktop client products.

## Previous verification on Vega for 0.4.2

The MacBinary `ClassicMCP-0.4.2.bin` is 666,496 bytes with SHA-256 `8968901f94dd5713fafb6c9e0f6cad4c5ae295b5c75ff2e6998d73dc1d2620f1`. Its Finder name is **Classic MCP**, type and creator `APPL/McPk`, with 665,044 data bytes and 1,267 resource bytes. These tests used Mac OS 9.2.1 on a 96 MiB disposable QEMU Mac with restricted networking, one loopback forward and no host shares. No physical Mac or desktop client configuration was involved.

* The official Node MCP SDK discovered 38 tools and received `pong` over HTTP and HTTPS, each with and without a token. The workflow invoked all 38 in every mode, including a two-fork file round trip and SimpleText edits. In each mode 144 pings across connection renewals ended with the same reported free heap as at the start. The opposite transport was refused. Tests covered untrusted TLS roots, wrong names, bad Host and Origin, duplicate headers, unsolicited credentials, missing and wrong bearer tokens, throttling and reauthorization on the same connection.
* **Activation.** Before the fix, 5 of 20 immediate foreground checks failed on reused HTTP connections with a bearer token. Reconnecting could hide the problem. `SetFrontProcess` queues a switch. The server now yields and checks the requested process serial number before returning success. The same 20 checks passed with and without a token. The regular workflow also passed 12 consecutive Finder and SimpleText checks in each of four modes, including already-front requests. It queried the front window and menu list with no client delay or retry, verified error `-600` on a missing app and checked Select All and Copy against a synthetic document.
* **Menu tracking.** A Finder `click` at (220, 10) opened Special. A separate ping timed out after 3.5 seconds, then the click timed out after 15 seconds. QMP Escape dismissed the menu and ping worked again. No command was selected. The same click now returns guidance in about 16 ms, with a subsequent pong within 32 ms of the original call in the HTTP test. This guard applies to the `click` tool. A locally opened menu can still block other applications.
* **Errors.** In Request Detail, Copy Error matched the returned `File not found (Mac OS error -43)` text. Both error and request survived relaunch. A JSON-RPC invalid parameter error and an HTTP 408 read timeout had diagnostics without saved bodies. The host sanitizer tests covered 10,000 exchanges, full 49,152-byte bodies, denied payload and header exclusion, token masking, journal rollover, interrupted diagnostic, body and index writes, reopening and clearing.
* **Upgrade from 0.4.1.** The new app displayed and copied the original JSON from a saved row, then saved a new request. With both applications on the guest hard disk, the new version reused the verified CA, token, URL and settings. The exported public CA matched the trusted root. The startup checkbox stayed disabled while a single alias pointed to the previous application. After switching startup via each copy’s Preferences, the new alias launched Classic MCP 0.4.2 on the second boot. The listener stayed closed until a local Start, then the SDK discovered 38 tools and ping succeeded with the original credentials. Disabling startup removed the alias. On the third boot the app stayed closed and neither protocol responded. The guest shut down and its disposable files were released.

## Previous verification on Vega for 0.4.1 at 981281d

The staged 666,112-byte MacBinary has SHA-256 `e9fcc3c713860eff38cf89ddd3cf0bcf437236606a6a295dd6e697e8fa1072ca`. Packaging verified the application’s `APPL/McPk` Finder metadata, 664,636 data bytes and 1,209 resource bytes. The Mac OS 9.2.1 guest used a disposable snapshot, restricted networking, a single loopback forward and no host shares. The following tests describe this earlier release.

* **Local activation.** The first launch rejected HTTP and HTTPS probes. One QMP mouse click on **Start Server** brought up the listener without Return or a second dialog. **Stop Server** left the app running. Two more button cycles, stopping partway through a request and relaunching with the server stopped passed.
* **Interface.** The 320 × 86 content area has a plain URL, green or red indicator and two buttons. Edit → Preferences… opened with native menu tracking. Command-comma also opened the window. Command-C in Server Status copied the displayed address. The Apple and Help menus stayed present across foreground application changes.
* **Logging.** The 0.4.0 upgrade test read a prior capture and recorded the next request automatically after the earlier build had capture switched off. Only Clear Log retains a confirmation dialog. The log regression exercised a denied request, 145 subsequent calls, restart, canceling Clear Log, copying a 22,025-byte upload request, reading 24 pages of a maximum-size body, and clearing and reopening. The host sanitizer suite also passed, including 10,000 records, segment rollover and partial writes.
* **Body sizes.** A separate host test sent authenticated pings padded to each length from 40 through 49,152 bytes. It used the native HTTP and JSON parsers and a memory-backed journal. Stored and inspected bytes matched the input in all 49,113 cases. The server refused a 49,153-byte body.
* **Client tests.** In each of HTTP, HTTP with bearer, HTTPS and HTTPS with bearer, the stock SDK listed the short tool names and pinged. The workflow invoked all 38 tools with synthetic fixtures. Each mode rejected the other transport. The HTTPS tests checked the exported CA fingerprint, untrusted root and wrong name. The bearer tests included missing and incorrect tokens and repeated use of a connection.
* **Network changes.** While the guest was serving, changing the mask for `10.0.2.15` from /24 to /25 stopped the server. Closed probes and Command-L with the log in front left the listener off. Clicking Start Server in the foreground restored access. Switching the interface to `10.0.2.16` stopped it again. Preferences showed the new address. The guest configuration was changed manually. DHCP lease renewal was not tested.

Only QEMU was used. This earlier build has not been deployed on the physical Mac or tested in the Claude or ChatGPT desktop clients. A full disk was tested by injecting partial file writes in the host test.

## Previous verification on Vega for 0.4.0 at 0452392

The 666,752-byte MacBinary has SHA-256 `ece7cc016ae38d5327df147486bb86fe423fe84cfad08aab02ef4acda3539f8f`. The local packaging check verified 664,714 bytes of PowerPC data, 1,725 bytes of resources and Finder type/creator `APPL/McPk`. Tests used Mac OS 9.2.1 in a disposable QEMU mac99 guest with 96 MiB RAM, no host shares, restricted networking and a single loopback forward. The following tests describe the previous release.

| Check | Observed result |
| --- | --- |
| Names | All 38 descriptors matched `91a37f1` after changing only their names. The old names all returned invalid parameters. Protocol ping returned an empty object and tool ping returned `pong`. |
| Clients | The stock MCP TypeScript SDK listed 38 tools and pinged in each mode. The SDK workflow exercised all 38 in HTTP and HTTPS, both with and without bearer authentication. It launched SimpleText, saved and verified synthetic data, inspected windows, sent input, verified a PNG, exercised file operations and compared both forks of a MacBinary transfer. |
| Desktop discovery | Codex CLI 0.166.0 found all 38 short names over HTTP with and without a token using a temporary home, an isolated app-server and only loopback access. No prompts or persistent client settings were used. |
| Boundaries | Start confirmation cancellation, Stop, Quit and a partial request during Stop produced no MCP reply. Each mode refused the opposite protocol. Negative checks covered Host, Origin, forwarding, duplicate headers, missing and wrong tokens, throttling and connection reuse. Both HTTPS modes rejected an untrusted root and wrong server name. The exported public certificate matched the fingerprint and TLS root. |
| Menu bar and status | The prior application menu bar in the guest lacked both ends. The new build displayed the Apple menu, File, Edit, Window, Help and the system Application menu. Opening Calculator from the Apple menu worked. The Application menu switched from Classic MCP to Finder, back to Classic MCP and to SimpleText. Quitting SimpleText returned to Classic MCP. Verified red stopped and green running lights, Copy URL, two full start/stop button cycles and log visibility. |
| Guest log | A captured body remained available after 145 more requests, turning capture off, quitting, reopening and canceling Clear Log. Copy All matched a 22,025-byte JSON upload and the guest file matched its 16 KiB of data. All 24 pages of a 49,152-byte request matched byte for byte. Confirmed Clear Log and relaunched. A rejected bearer request and a capture-off request both lacked bodies. Reported free heap was unchanged across 144 pings per mode. |
| Host tests | AddressSanitizer and UndefinedBehaviorSanitizer checks covered 10,000 rows, all tool names, exact accepted bytes, bounds, segment rollover, clear, restart, blocked internal filenames, invalid and denied bodies, and injected partial body and index writes on a full disk. The portable codec suite also passed. |

Disk-full failures were simulated on the host. This build has not been run on the physical Mac, in Claude or ChatGPT, or on Mac OS 8. Startup alias and address-change boot tests below are from the previous build.

## Previous verification on Vega (0.3.0 at 91a37f1)

Mac OS 9.2.1, QEMU mac99, 96 MB, PowerPC MacBinary SHA-256 `b1bdfd751c5120d1a3e315b79bdb0a8346813173b683fb4a0570dac9804bd8cf`. The following results describe the previous version. Its RAM-only preview behavior has since changed.

| Check | Observed result |
| --- | --- |
| HTTP, HTTP + bearer, HTTPS, HTTPS + bearer | In each mode the stock MCP TypeScript SDK 2.6.0 on Node 22.17.1 listed 38 tools and pinged the guest. The SDK workflow invoked all 38 successfully in each mode, including PNG, SimpleText, input, clipboard, dialogs, search, copy, rename, move, no-overwrite refusal and byte-identical two-fork MacBinary transfer. MCP revision 2026-07-28. |
| Client discovery | Installed Codex CLI 0.166.0 discovered 38 tools both with and without a bearer over HTTP. An isolated stdio app-server process used [`mcpServerStatus/list`](https://developers.openai.com/codex/app-server/) with the QEMU loopback URL and the guest IP Host header, temporary home directories and loopback-only outbound access. This was discovery only, with no prompts or persistent configuration changes. Claude Code, ChatGPT, Codex over TLS, Mac OS 8 and physical hardware remain unverified with this build. |
| Boundaries | The opposite protocol failed in every mode. Both HTTPS modes rejected a wrong name and an untrusted CA. Export matched the public root. Unexpected Host, Origin, proxy and duplicate headers failed. Missing, malformed and wrong tokens failed, including a sensitive call and a reused connection. Five failures triggered throttling. Draft cancellation kept the prior token, saving a replacement rejected it. |
| UI and resource use | Two full button stop/start cycles. Stopping during a partial request or a ten-second window wait closed the connection without returning a tool result. Preferences stayed open when stopping. No listener before Start or after Stop or Quit. 144 pings per mode with unchanged reported free heap before and after each run. Inspector checked through its controls, double-click, select/copy, correct coordinates, missing and denied requests, oversized redaction and eviction while open. |
| Cold boot and address change | Verified the local app and the startup alias with a 552-byte resource fork. After a cold boot from `10.0.2.15` to `10.0.3.15`, Classic MCP opened with the server stopped. Turning startup off removed only the alias. All 38 tools passed over HTTPS with the original CA and bearer. Explicit HTTP without a token also survived an app restart, and reselecting both protections reused the saved keys. A lease change during a live connection was not simulated. |
| Native sanitizer tests | Both builds passed, including 10,000 summary events, bounds and redaction, integer extremes, private subnet and netmask cases, four mode encodings, protected legacy decoding, malformed settings and request guards. |
