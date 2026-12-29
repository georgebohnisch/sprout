# Sprout for Mac OS 9

One PowerPC application serves [57 native tools](native-extensions.md) directly to a local Streamable HTTP MCP client. It handles the network, JSON, screenshots, transfers and Toolbox calls. There is no Python bridge, shared directory, background helper, OAuth service or client certificate requirement.

**Start on a trusted, isolated LAN. Anyone on the permitted subnet can control the Mac and run AppleScript with the user's privileges in the default mode.** A fresh installation opens with **Server Stopped**, HTTP, no authentication and startup disabled. HTTP exposes the screen, clipboard, files, input and any token to observation or replay. HTTPS plus a bearer token is the recommended combination for private work. Never expose the server port to the internet or forward it through a router, proxy, tunnel or VPN.

## Upgrading

Sprout is the new name for Classic MCP. The Mac application, Finder icon label and MCP server information now say `Sprout`. Use that name in process and window filters. Existing client registration names and server URLs can stay the same. New public certificate exports are named `Sprout.pem`. Previously exported files and the issuer name on an existing certificate stay valid until expiry or replacement.

**From Classic MCP 0.4.9 through 0.5.2.** All 57 tools, connection settings, certificates and the journal carry over. A saved **Start server on launch** choice in 0.5.1 or 0.5.2 still applies. Older installations and fresh installs start with that setting off.

1. Disable **Launch at startup** in the previous copy, click **OK** and quit. Keep the old copy for rollback. Run one version at a time.
2. Expand `Sprout-0.5.3.bin` with StuffIt Expander on the same Mac. Open **Sprout** on the local hard disk. Its Finder creator is still `McPk`. Leave the preferences, HTTPS identity, token and logs in place. No migration or new keys are needed.
3. Check **Edit → Preferences…**. Re-enable **Launch at startup** if desired. An alias pointing at another copy disables the checkbox. Disable it in that copy first. If the old app is missing, inspect the alias in Finder before moving it out of Startup Items.
4. If stopped, click **Start Server** locally when ready. The existing URL still works. The name `pink-mac.home.arpa` remains the certificate name for compatibility with existing DNS mappings. Previously trusted public certificates continue to work on the same installation.

**From 0.4.8 or earlier.** Refresh the client catalog. Replace `heartbeat` and `get_about` with `get_status`. Remove `list_targets` and all `target` arguments. Each server controls its own Mac. Use `get_front_state` to inspect foreground UI and `screenshot` with `{"max_width":320,"color":"indexed"}` for a smaller image. Upload overwrites apply the incoming file type, creator and supported Finder flags. [Text edits](native-extensions.md#inspect-and-edit-classic-files) preserve existing metadata.

**From 0.3 or earlier.** Use short tool names such as `ping` and `screenshot`. Remove the old `classic_mac_` prefix. Clients may still add a namespace such as `mcp__classic__ping`. Keep mutual TLS enrollment files with the [retired build](legacy-mtls-history.md). This app does not read them.

**Rolling back.** Before opening 0.5.0 or earlier, stop the server, uncheck **Start server on launch**, save and quit the newer copy. The option uses a new settings tag only when enabled. Older versions reject that tag. Turning the option off restores the earlier format. Before returning to a version older than 0.4.3, set the port to **19862** and click **OK** in the newer app. Older builds reject the custom port format. Back up the local journal before downgrading.

## First launch

1. Copy Sprout to a local disk retaining both forks. Expand `Sprout-0.5.3.bin` with StuffIt Expander if necessary. Keep the [previous mTLS app](legacy-mtls-history.md), its `MCP Identity` and unlock code separate. This build uses its own preferences. An existing HTTPS + bearer profile from `9f4cfd7` keeps both protections.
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
3. Choose **OK**. Reopen Preferences while stopped. **Export Certificate** (Command-E) creates `Sprout.pem` on the Desktop and refuses to overwrite an existing file. It contains only the public CA. Transfer it to the client and [verify the fingerprint](#client-trust) against the local display before trusting it.
4. The server uses TLS 1.3 at `https://pink-mac.home.arpa:19862/mcp`. Point that name at the IP address shown in Preferences. Only the chosen protocol listens. TLS failure never selects HTTP.

**Launch at startup** tells Finder to open the application when the Mac starts. Space toggles the checkbox when no text field is active. By itself this leaves the server stopped.

**Start server on launch** makes one attempt to start listening each time the application opens, whether opened manually or by Finder. It uses the saved port, transport and authentication settings. Enable both checkboxes to run the server at startup. Saving these choices leaves the current session stopped. To undo automatic listening, stop the server, uncheck **Start server on launch** and click **OK**.

Use automatic start only on a trusted private LAN. Each launch uses the current eligible interface. If TCP/IP is unavailable, the port is busy or the saved configuration fails validation, the server stays stopped. Correct the problem and start it locally. Neither **Stop Server** nor a network change triggers an automatic restart.

The [startup code](../native/classic/startup.c) uses the active System Folder’s Startup Items. It creates a `Sprout Startup` item and resolves the [Finder application alias](https://dev.os9.ca/techpubs/mac/Toolbox/Toolbox-459.html) in Temporary Items, then moves it into place. It checks ownership, catalog IDs, file type and target with a quick [Alias Manager search](https://leopard-adc.pepas.com/documentation/mac/pdf/Files/AliasManager.pdf). Conflicting files, duplicates and unresolved aliases are left alone. Inspection is bounded to 512 entries and 32 KiB per candidate resource fork. Turn startup off before replacing the application.

**Shortcuts.** With Server Status in front, **File → Start Server** or **Stop Server** uses Command-L. Command-L can also stop a running server from Preferences. Command-S does nothing. Command-I shows About. Both About and Clear Log allow the server to keep responding. Return confirms the front dialog, Escape or closing cancels. In Preferences, Command-T switches transport, Command-B toggles bearer authentication, Command-P selects the port, Command-G generates a token, Command-E uses the primary certificate action and Command-R opens replacement setup. Stop the server before changing settings.

### About Sprout

Choose **Apple → About Sprout…** or press **Command-I** with Sprout in front. The version matches Finder’s Get Info and the version returned to MCP clients. The server keeps responding while the window is open. Click **OK** or press Return or Escape to close it.

![About Sprout on Mac OS 9.2.1](sprout-about.png)

### Interface references

The status panel and separate log follow the compact server windows in the user's OS 9 reference. Preferences uses real Window, Control and Menu Manager objects, native checkbox and button definitions, a system font for headings, Geneva for notes and Monaco for exact values. The masked field, rules, labels and default ring use QuickDraw. [Apple’s Appearance Manager guidance](https://dev.os9.ca/techpubs/new/ProgWithAppearanceMgr/Appearance.8.html), [Platinum layout measurements](https://macrewind.com/techpubs/mac-os-8-human-interface-guidelines/control-layout-guidelines/) and [button behavior](https://dev.os9.ca/techpubs/mac/HIGuidelines/HIGuidelines-146.html) informed the implementation. The default and cancel buttons are 58 by 20 pixels with a 12-pixel gap.

Period comparisons included [Finder Preferences](https://vintageapple.org/macbooks/pdf/Mac_OS_9_The_Complete_Reference_2000.pdf#page=99), [Internet Explorer 5 on Mac](https://help.juno.com/support/browser/msie52-start.html) and [Sherlock 2](https://vintageapple.org/macbooks/pdf/Mac_OS_9__Book_2000.pdf#page=193). Sprout has few enough settings for four short, labeled groups in one 426 × 388 content area. All fit at 640 × 480. Platform checks used **Mac OS 9.2.1** in QEMU. The earlier Mac OS 8 interface references do not establish Mac OS 8 binary compatibility or theme support.

For About Sprout, we compared **About This Computer** in Finder and **About SimpleText** in SimpleText 1.4 on Mac OS 9.2.1. The dialog uses the same 32-pixel icon as Finder, a small Geneva caption and the standard [About box](https://dev.os9.ca/techpubs/mac/HIGuidelines/HIGuidelines-98.html) OK button. The [extended dialog resource](https://dev.os9.ca/techpubs/new/DialogMgr8Ref/DialogMgrRef.9.html) sets `kDialogFlagsUseThemeBackground` so the Dialog Manager draws the current system background and keeps the icon in color.

### Switching applications and using menus

After `activate_app`, the server checks the front process before returning success. If a connection drops, check `get_front_window` on a new connection before issuing another action. A missing application gives a Mac OS error. When a document may still be opening, use `wait_for_window` with an owner, title and timeout.

A mouse click on a menu title can leave Mac OS 9 tracking that menu while other applications cannot respond. Sprout declines `click` in the menu bar. Use `get_menu_items`, then `menu_select` for a unique Command shortcut or `key_press` for the appropriate key combination. A menu that is already tracking may require a local Escape. Check the result before retrying a timed-out action.

An installer on physical hardware sometimes accepted a click before its next window or volume appeared. Another read could lose its socket during that transition. After a click, drag, key, typed text, menu command or application event, Sprout 0.4.3 and later send the result with `Connection: close`. Clients can use a fresh connection for the next observation. A lost reply leaves the action’s outcome unknown. After a mount or eject command, use [`wait_for_volume`](native-extensions.md#waiting-for-a-volume) before repeating input. For other actions, check `get_window_controls` or `screenshot`. These observations do not establish the cause of a particular disconnect.

`quit_app` and a quit sent by `send_appleevent` acknowledge sending an Apple event. The target can ignore the event, delay exit, or display a modal dialog. Check `wait_for_process` with `state` set to `exited`, `wait_for_dialog` and the screen. A restart-only dialog may require local intervention. There is no force-quit tool.

### When an alert holds the event loop

If another program keeps control of the Mac, try `screenshot` with the full display or a region. Use full-resolution coordinates for `mouse_move` and a single `click`, or send one `key_press`. Check the next screenshot. A successful click acknowledges button-down and schedules release. It does not say the application accepted it. Return can confirm an action that changes a file. Read the prompt before choosing a response.

After about 1.5 seconds inside an idle `WaitNextEvent`, an [Open Transport system task](https://leopard-adc.pepas.com/technotes/tn/tn1033.html) can service the same listener. The timer only schedules work. The regular parser, session checks, peer restrictions and request log still apply. The app does not open an additional port. It finishes each such reply with the connection closed. Discovery and `ping` remain available. Window-based capture, double clicks, drags, typing whole strings and other tools return a busy error until normal event processing resumes.

This requires the foreground app to allow system tasks. It cannot recover a hung Mac, interrupt a tool already inside a Toolbox call or guarantee that an application honors a key. Service time is bounded. For slow links try a smaller region or `max_width`. Never replay input after a timeout without checking what happened.

### Server Status and Request Log

![Running HTTP on the isolated guest](sprout-status.png)

The 320 × 86 panel shows **Server Running** with a green lamp or **Server Stopped** with a red lamp. The lamp indicates listener state only. The status window displays the MCP URL as plain text. The two buttons control the log window and listener. Open **Edit → Preferences…** or press Command-comma for connection settings. Edit → Copy or Command-C copies the address while that window is in front. Command-L toggles the listener. There is no session expiry. Individual requests, idle sockets, incomplete uploads and waits remain bounded. Request and error counts restart when you quit.

Sprout installs a native menu bar with an Apple menu, File, Edit and Window. Mac OS supplies Help and the Application menu. [AppendResMenu](https://macrewind.com/techpubs/mac-toolbox/appendresmenu/) populates the Apple menu with this Mac's Apple Menu Items. The earlier build inserted only three application menus and omitted the Apple menu. The OS 9 desktop still draws the actual list of running apps. An MCP menu query may return blank labels for dynamically drawn Apple Menu Items. To verify them, open the Apple menu locally, launch Calculator and quit it. With SimpleText also open, switch between Finder, Sprout and SimpleText using the menu at the right edge.

![Client IP, method or tool, result and log controls](classic-log.png)

* Start Server leaves a closed log hidden and an open log open. **Hide Log**, the close box and Command-W hide it while logging continues. Use **Show Log** or Window → Request Log (Command-2). Command-1 selects Server Status.
* Each row shows local time, the peer IPv4 address from Open Transport, the MCP method or exact tool name, and the outcome. A proxy or QEMU forwarding may affect the peer address. Widen the window to see request size in bytes. A dash indicates no length was available.
* **Running** becomes **OK** or **Error** when an accepted operation finishes. Errors from a valid tool call retain the request. Invalid, denied and failed exchanges record diagnostic metadata without a request body. Older 0.4.0 rows may have different outcomes or lack a body. The client can send multiple requests on one connection.
* Scroll or use the arrow keys, Page Up, Page Down and Home. End resumes following new requests. **Clear Log** or Command-K asks before clearing all completed entries and saved bodies. A running request and the current counters remain. Quit keeps completed entries.

![The accepted request for a file that does not exist](classic-detail.png)

Sprout automatically saves each accepted incoming JSON-RPC body, up to the existing 49,152-byte protocol limit, starting with the first request. This applies on a fresh install and on upgrade regardless of the old checkbox. The journal has no automatic expiry. **Clear Log** asks for confirmation and clears completed records. Quit keeps them. It does not erase the Clipboard, backups or unallocated disk space.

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
3. Map `pink-mac.home.arpa` to the IP displayed by Sprout in private DNS, or add a hosts entry on the client. For example, `192.168.1.42 pink-mac.home.arpa`. On macOS and Linux the file is `/etc/hosts`. On Windows it is `%SystemRoot%\System32\drivers\etc\hosts`. Use the real current address. Keep the URL `https://pink-mac.home.arpa:19862/mcp`. The certificate identifies this DNS name. TLS clients should use it even when the address changes. The name uses the [private home namespace](https://www.rfc-editor.org/rfc/rfc8375.html).
4. Enable certificate verification and use the same DNS name in the URL. If **Require bearer token** is checked, set the Authorization header on every request. With that option off, omit Authorization entirely. Unexpected, duplicated or malformed credentials fail.

```sh
# macOS or Linux with OpenSSL
openssl x509 -in Sprout.pem -noout -fingerprint -sha256

# Windows PowerShell, macOS or Linux with Node 22
node -e "console.log(new (require('node:crypto').X509Certificate)(require('node:fs').readFileSync('Sprout.pem')).fingerprint256)"
```

### Connection examples

These are **local client** examples. A cloud-only connector cannot reach a private LAN address. The guest accepts native clients without an Origin header. Avoid browser connectors or public forwarding. MCP traffic can stay local while a client still sends results to its model provider. Consider what is visible on the Mac before giving an agent control.

For the factory mode, substitute the actual HTTP URL in either client. In the Claude Code JSON below remove the `headers` property and the preceding comma. In the Codex command omit `--bearer-token-env-var SPROUT_TOKEN`. No CA variables are needed for HTTP. In HTTPS mode without a token, keep CA trust and omit the token options. When connecting over HTTP with a token, use a disposable secret appropriate for an isolated lab.

```sh
# Example only. These commands would register the server in the chosen client.
claude mcp add --transport http sprout http://192.168.1.42:19862/mcp
codex mcp add sprout --url http://192.168.1.42:19862/mcp
```

The following examples use **HTTPS with a token**. The [QEMU suite](#reproduce-the-qemu-test) connects with the TypeScript MCP SDK. The CLI commands are setup examples. No desktop settings are needed for the tests.

**Claude Code.** The [MCP configuration guide](https://code.claude.com/docs/en/mcp) covers HTTP servers, header values and environment expansion. For [custom CA trust](https://code.claude.com/docs/en/network-config) set `NODE_EXTRA_CA_CERTS` before launching the client. Supply `SPROUT_TOKEN` via a private prompt or password manager in that same environment. In a trusted project's `.mcp.json`, merge the `sprout` entry with any existing `mcpServers`. The environment reference keeps the token out of the JSON file. Review the trust of the project and tools before enabling them.

```json
{
  "mcpServers": {
    "sprout": {
      "type": "http",
      "url": "https://pink-mac.home.arpa:19862/mcp",
      "headers": { "Authorization": "Bearer ${SPROUT_TOKEN}" }
    }
  }
}
```

**Codex CLI.** The [MCP configuration reference](https://developers.openai.com/codex/mcp/) documents `bearer_token_env_var`. The [Codex HTTP client source](https://github.com/openai/codex/blob/main/codex-rs/http-client/src/custom_ca.rs) supports `CODEX_CA_CERTIFICATE` for PEM trust. Check that the installed version's MCP transport honors the variable before relying on this example. If certificate validation fails, stop and check the name, CA and client support. Avoid disabling validation.

```sh
# macOS / Linux example, for a future local client shell
export NODE_EXTRA_CA_CERTS="$PWD/Sprout.pem"   # Claude Code or Node
export CODEX_CA_CERTIFICATE="$PWD/Sprout.pem"  # Codex
# Load SPROUT_TOKEN privately first. This command registers a server.
codex mcp add sprout --url https://pink-mac.home.arpa:19862/mcp --bearer-token-env-var SPROUT_TOKEN
```

```powershell
# Windows PowerShell environment for the chosen client
$env:NODE_EXTRA_CA_CERTS = (Resolve-Path .\Sprout.pem).Path
$env:CODEX_CA_CERTIFICATE = (Resolve-Path .\Sprout.pem).Path
```

The optional one-shot diagnostic client supports four explicit modes. For example, run `node tools/sprout.mjs check 192.168.1.42 http` for a new installation. Replace the IP and final argument to match the Mac. Select `http-bearer`, `https` or `https-bearer` as appropriate. Supply `SPROUT_CA_FILE` for HTTPS and `SPROUT_TOKEN` privately for bearer mode. For a custom port prefix the command with `SPROUT_PORT=60443` (substitute the saved port). Omitting the mode outside QEMU retains the previous diagnostic default of `https-bearer`. It never retries under a different security policy. The previous `CLASSIC_MCP_TOKEN`, `CLASSIC_MCP_CA_FILE` and `CLASSIC_MCP_PORT` names still work with the diagnostic client.

### DHCP and local scope

While connected, call [`get_network_info`](native-extensions.md#network-information) with `{}` to see the active IPv4 address, MAC address, router, primary DNS and DHCP status. The call reads local settings. Use `ping` to verify that the MCP server is responding.

The app uses [Open Transport interface settings](https://dev.os9.ca/techpubs/mac/OpenTransport/OpenTransport-140.html) to bind one [private IPv4](https://www.rfc-editor.org/rfc/rfc1918#section-3) address on the selected TCP port (default 19862). It allows peers in the connected subnet, restricted further to the same /24. A missing or malformed netmask, public address, self, subnet broadcast or network address fails closed. The server rejects Origin headers, unexpected Host values and common proxy forwarding headers. An HTTP Host must match the bound address or the fixed server name with the exact port. Clients may omit only the standard port for the selected scheme (HTTP 80 or HTTPS 443). See the [MCP Streamable HTTP security considerations](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports). Local networks and IP filters alone do not establish client identity.

While running, Sprout checks the interface about once a second and before authorizing requests. An address change, netmask change or lookup failure stops the server. Check that you trust the new network before choosing **Start Server** locally. If the address was temporarily unavailable when Sprout stopped, open Preferences to read the new address. The status URL updates on Start. Update an HTTP client’s IP URL or update the HTTPS name in private DNS or the client’s hosts file. The certificate and token can stay the same. This prototype has a single fixed DNS name. It cannot distinguish trusted devices from other machines on the same LAN, or reliably identify a forwarding device that rewrites source addresses. Never forward this port.

## Storage and recovery

* There is no verified system CSPRNG on this test installation. The [Mbed TLS provisioning guidance](https://mbed-tls.readthedocs.io/en/latest/kb/how-to/how_to_integrate_nv_seed/) describes the need for unique initial random data. This build supplies two 128-byte entropy polls from a 256-byte CSPRNG input. A simple diversity check rejects obvious placeholders but cannot certify randomness.
* The Mbed TLS HMAC DRBG generates a fresh successor on each initialization of an existing identity. The app stages the record, checks it, renames or exchanges the file, flushes and reads it back before permitting TLS traffic. There is no clock or Toolbox random fallback. The entropy callback fails closed if asked for more bytes. A future DRBG reseed requiring additional randomness can require a local restart. Restarting from saved state adds no new independent entropy.
* `System Folder:Preferences:MCP TLS Server` stores the startup choice, port, connection settings and, when provisioned, the server’s P-256 key, public certificates, bearer token and successor seed **in clear on the local disk**. The checksum catches corruption. It cannot protect against a malicious writer. The issuer private key is discarded after signing. The app exports only a public certificate. Direct tool paths to the internal state are blocked. Classic Mac OS has no isolation from other software or a person with full desktop access. Trust all operators and software on this Mac.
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

Supply the original 0.4.9 MacBinary built at `facc1bc` (SHA-256 `d06d1a2c67a7df22bcf367d57606861e425ec39bf4cc1b21d81545ab0cd205fc`). The launcher checks the entire original archive. Rebuilding that revision can change the MacBinary dates and header CRC even if both forks match. If you lack that exact file, use the [single-boot smoke test](#single-boot-smoke-test) or the [volume suite](#test-a-live-eject-and-remount). Keep the launcher running until the last shutdown.

```sh
export CLASSIC_MCP_PREVIOUS=/absolute/path/to/ClassicMCP-0.4.9.bin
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

The [suite](../tools/classic-suite.sh) checks the forward destinations before driving the guest. It runs the earlier app, reads the same journal with this build, copies the new app to the local disk, checks both forks and the bundle flag, and records `scratch/classic/finder-large.png`. Inspect the Finder icon visually. It tests invalid ports and Cancel, log visibility, capture and errors, the HTTP workflows and bearer rejection. It also verifies an exact 32 KiB text edit with a 32,769-byte resource fork across multiple transfer blocks. A QMP title-bar hold delays activation past the idle interval. The test checks that the queued request completes on the same connection and a quiet connection still expires. File waits cover missing ancestors, invalid paths and timeouts. The workflow uses a synthetic SimpleText document, reads its save prompt, cancels by label and compares data and resource forks after a targeted edit. It checks the app’s SIZE and version resources and decodes three PNG formats. The inventory tests compare the active folders with `list_folder`, check the Geneva and Hoefler Text families and add inert text fixtures only in the guest’s disabled Extensions and Control Panels folders. The scripting tests use synthetic calculations, controlled failures and a Finder version query. A local Stop during a bounded loop must disconnect the client before restart. It types fresh random setup input privately and stores a synthetic token only in the disposable lab profile on the host. The test reuses this throwaway token across modes. Rotate tokens exposed to HTTP on a real Mac.

When the first phase **finishes**, read the two public fingerprint lines from the guest Preferences in `scratch/classic/check.png`. Set `FP` to those 64 lowercase hexadecimal digits in order. The [certificate checker](../tests/classic_public_ca.c) deliberately fails the initial untrusted TLS handshake, saves the public root only on a match and sends no MCP data before verification. All subsequent TLS requests validate the server name and chain.

```sh
tools/classic-suite.sh trust "$FP"
# Wait for Finder to launch Sprout and show Server Running.
tools/classic-suite.sh second
# Wait for Finder alone on the third boot, on the new subnet.
tools/classic-suite.sh third
```

The trust phase repeats the workflows over HTTPS with and without a bearer token. It enables both startup options and checks that only the custom port responds. The second boot connects without a Start command, checks HTTPS, bearer authentication, the alias and the copied URL, then disables both options. On the third boot verify that Finder is frontmost and Sprout is absent. The test starts the local copy manually after the IP change and checks the original trust, bearer, port and absence of the alias. It then switches the guest to HTTP at the default port, checks that the token is still required, turns it off and verifies the copied address. The first phase also saves the two synthetic documentation windows under `scratch/classic/guest-*.png`. Normal shutdown removes the temporary overlay, fixture token, CD and CA. Check that `scratch/classic/live` and `scratch/classic/lab.sock` are gone.

### Single-boot smoke test

Without the previous binary, run `tools/classic-qemu.sh 2`. In the second terminal set `NATIVE_CLASSIC=1` as above, wait for Finder, then run the following with fresh guest settings.

```sh
export CLASSIC_MCP_LAB_MODE=http
node tools/native-qmp.mjs close-windows select-cd open select-sprout open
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

### Test a blocking GameBox alert

This optional regression uses GameBox Classic 1.1.0, an English Mac OS 9.2.1 guest at 1024 × 768 in Millions of Colors, and a disposable application. No third-party program or disk image is included. Use a private, standalone test image with GameBox already installed, or put a two-fork copy on the disposable guest using `upload_file`. Use the restricted single-boot lab above. Keep QEMU's host forwarding on loopback.

1. Set up a new GameBox profile named `Lab`. Add a disposable application named `Jelly` with creator code `????`. One way to make the fixture is to copy an unconfigured test application onto a temporary HFS image, then use `hattrib -c '????' :Jelly` on the copy. Preserve both forks. Never use a real game or personal application.
2. Select Jelly as the only title. Keep the default GameBox window at (256,109) and leave the mouse alone. The test checks the window and samples the label before clicking Play. It checks the rendered prompt before clicking No and checks the cancellation message before sending Return.
3. In the same environment as the single-boot test, run the following commands. Match `CLASSIC_MCP_LAB_MODE` to the server. The first uses the MCP SDK for all input and screenshots. The second opens the prompt locally with a QMP click during an idle connection, then uses MCP for the entire recovery.

```sh
node tools/classic-gamebox-test.mjs
node tools/classic-gamebox-test.mjs --idle
```

The test uses RGB checksums of fixed English labels, so a different theme, font or window position can invalidate it. To verify the default button separately, use only a disposable fixture. Return on the first prompt applies an identifier to the file and can launch it. The automated test always declines.

### Exercise HTTPS recovery

Use a fresh `tools/classic-qemu.sh clock` run. The overlay boots with three emulated dates. No host clock setting changes. In a second terminal use `export NATIVE_CLASSIC=1 CLASSIC_MCP_LAB_MODE=http CLASSIC_MCP_PORT=19862` and `q() { node tools/native-qmp.mjs "$@"; }`. Wait for the Finder on each boot. On the first boot dismiss the completed disk check if present. Inspect `scratch/classic/check.png` after each screen command.

1. In 2024, run `q close-windows select-cd open select-sprout open preferences toggle-https export-certificate setup-keys close-preferences preferences screen`. Confirm expiry in 2025. Use `q cancel-preferences status-window quit-app power-key return` to reboot.
2. In 2015, run `q close-windows select-cd open select-sprout open toggle-server preferences export-certificate screen`. Expect an invalid clock and a disabled server. Check `node tools/classic-boundary.mjs closed`, then reboot the same way.
3. With the current clock, repeat the launch and closed check. Expect expiry. Run `q replace-certificate setup-keys cancel-preferences toggle-server preferences screen` and verify cancellation restored the old expiry and the listener is still closed.
4. Run `q replace-certificate setup-keys close-preferences status-window quit-app select-sprout open preferences export-certificate screen`. The relaunched app must show a new expiration and fingerprint and remain stopped. Run `tools/classic-suite.sh clock-trust FINGERPRINT` using the 64 digits from that display. This checks the public root, requests the tool list over verified HTTPS, checks the exported certificate, and shuts the lab down.

### Test a live eject and remount

Use a separate boot with `tools/classic-qemu.sh volume` in terminal 1. This attaches a second, disposable read-only HFS CD called **Volume Fixture**. Use the same clean Finder desktop as above, with no other items starting with “Volume”. For all four modes, start with Finder ready in terminal 2 and use the two commands below. Wait for the first command to finish. Read the new public fingerprint from the two lines in `scratch/classic/check.png` as above and set `FP` before the second command. The second phase shuts the guest down.

```sh
tools/classic-suite.sh volume
# Set FP to this guest's 64 hex digits after checking its public fingerprint.
tools/classic-suite.sh volume-trust "$FP"
```

The [test](../tools/classic-volume-test.mjs) starts each MCP wait before driving Finder's Put Away command or closing the emulated CD tray. It verifies both transitions against `get_volumes`, then checks that stopping locally interrupts a pending wait and the server can start again. The test uses the new app, one loopback forward and the scratch boot disk. Each mode also runs the usual SDK, security and full tool workflow checks.

For a quick default-HTTP run, use the single-boot smoke commands above with `tools/classic-qemu.sh volume` in terminal 1. In terminal 2, substitute `node tools/classic-volume-test.mjs` for `node tools/classic-ui-test.mjs --workflow`.

## Verification

### Sprout 0.5.3

`Sprout-0.5.3.bin` is 735,360 bytes. Its SHA-256 is `88621248d00bdcf3d2b8ff678f78712a38ac8d64351159735eb6ffcd0e01806e`. The PowerPC application keeps creator `McPk`. The package checks compare the Finder name, About menu, dialog, theme flag, version, icon family and both forks with the build.

On disposable Mac OS 9.2.1 guests, the rename passed all 57 tools over HTTP and HTTPS, each with and without a bearer token. The three-boot test read a 0.4.9 journal, verified certificate export and trust, started Sprout through an alias on port 60443, disabled startup and reconnected on a second subnet.

After the About layout changed, the final package passed the 57-tool HTTP workflow again. Both the Apple menu and Command-I opened the window. The MCP client received a ping reply, inspected the controls and captured the dialog while it remained open. OK, Return and Escape dismissed it. These checks used QEMU with restricted loopback forwarding. This build has not been tested on a physical Mac.

### Classic MCP 0.5.2

The tested `ClassicMCP-0.5.2.bin` is 735,232 bytes with SHA-256 `76faa3b6d4b7754d8967d30a43cf91a4aef943ff17b173b1fb20ae17df75d97e`. Verification used disposable Mac OS 9.2.1 in QEMU and loopback-only forwarding. Physical hardware remains untested for this version.

- **GameBox Classic 1.1.0.** The [identifier prompt regression](#test-a-blocking-gamebox-alert) passed over HTTP and HTTPS, each with and without a bearer token. A new MCP connection discovered all tools while the prompt remained open. Full and cropped screenshots, mouse movement, clicking No and pressing Return on the cancellation alert worked. A screenshot without the required token received HTTP 401. The idle-connection variant also passed over HTTP and authenticated HTTPS.
- **Keyboard on the original prompt.** In a separate test, Return chose Yes. GameBox changed the disposable application's creator from `????` to `JELY` and launched it. Escape did not dismiss the prompt during development.
- **Normal service.** The SDK workflow passed all 57 tools over default HTTP and HTTPS with a bearer token. The 1.5-second threshold lets SimpleText's Save dialog continue to use normal window inspection.
- **Host and package.** 27 native and compatibility checks, 18 Python tests and three package checks passed. Finder on the guest hard disk displayed Sprout at 32 pixels and the application menu displayed the 16-pixel drawing. Tests checked both forks, the icon masks and the full-color pixels.

### Classic MCP 0.5.1

The key-free `ClassicMCP-0.5.1.bin` tested in QEMU is 734,720 bytes. SHA-256 `cdc4f8927711166be3d396d9288bd1adf24c3bf6df10e5e50ed58db85c4aca2a`. The data and resource forks contain 721,860 and 12,589 bytes respectively. The tests used a disposable Mac OS 9.2.1 guest with 96 MiB of RAM and loopback-only forwarding. A physical 0.5.1 retest is still pending.

- **Host and package.** 27 native and compatibility test groups, 18 Python tests and three package checks passed. The profile tests cover both launch choices with HTTP and HTTPS, with and without a bearer token, at the default port, a custom port and both port limits.
- **Tool workflows.** The [SDK workflow](../tools/classic-ui-test.mjs) verified and called all 57 tools in each of the four connection modes. It also checked the foreground process immediately after SimpleText exited.
- **Queued activation.** On 0.5.0 a short title-bar hold let the request through. A hold longer than the one-second idle window reproduced a lost reply. In 0.5.1 the server reads pending data before declaring the connection idle. The same activation reached Finder on the reused connection, and a genuinely idle socket still expired. No action was replayed. The precise timing of the original iMac disconnect remains unknown.
- **File waits.** Nested missing parents matched `absent`, timed out for `exists` and `stable`, and matched `exists` after creation. A missing volume, a file used as a parent, and a directory used as the final file still returned errors.
- **Startup.** The [three-boot suite](../tools/classic-suite.sh) checked Cancel, explicit Stop, manual relaunch without an alias and the 0.4.9 journal upgrade. On the second boot Finder launched Classic MCP and the SDK connected to HTTPS with a bearer token on port 60443 before any Start command. The default port stayed closed. With both options disabled, the third boot reached Finder alone on a different subnet. Manual launch stayed stopped until Start. The saved certificate, token and port still worked after the address change.

### Classic MCP 0.5.0

The key-free `ClassicMCP-0.5.0.bin` tested here is 730,624 bytes. SHA-256 `6c6755d2b44937c7ef9daf1d75b1819afb50057e9c4c5e073eb32234b7522dd1`. The application’s 717,758-byte data fork and 12,589-byte resource fork matched a separate clean build byte for byte. The file dates and corresponding MacBinary CRC can differ between builds.

| PowerPC build measurement | 0.4.9 | 0.5.0 |
| --- | ---: | ---: |
| Static zero-initialized storage (BSS) | 377,780 B | 279,468 B |
| MacBinary package | 734,720 B | 730,624 B |

The linker's BSS reduction is 98,312 bytes. [One workspace](../native/kit/workspace.h) serves one tool at a time. Operations that overlap in lifetime, including JSON parsing, journal staging and PNG compression, still have separate storage. The Finder memory partition remains 1,024 KiB minimum and 1,536 KiB preferred. These are build measurements. Performance on a physical iMac remains unmeasured for this release.

- **Host checks.** The native and compatibility scripts reported 26 passing groups, including 57 tool schemas, 110 invalid argument cases, 10,000 log exchanges and interrupted writes. Three package checks verified the Finder resources, fork layout and MacBinary CRC. All 18 Python tests passed.
- **Upgrade and startup.** The three-boot QEMU run used Mac OS 9.2.1, a read-only base and a disposable overlay. It verified 0.4.9 journal continuity, failed-request details, a 49,152-byte body across 24 pages, startup alias removal, port 60443, certificate trust and changing subnets. This run preceded the final consolidation of input argument parsing and cooperative waits.
- **Final package in QEMU.** The [live media suite](#test-a-live-eject-and-remount) ran the packaged app over HTTP and HTTPS, each with and without bearer authentication. The SDK matched all 57 names to the README and invoked every tool successfully in each mode. The test ejected and remounted a disposable CD during active waits, then checked that Stop Server interrupted a pending wait. The client rejected an untrusted CA and the wrong server name. QEMU allowed only loopback forwarding, with no host shares.
- **Memory and transfer regressions.** In each mode, the guest reported the same free heap in KiB before and after 144 pings. The [file workflow](../tools/classic-ui-test.mjs) verified a 65,539-byte transfer, an exact 32,768-byte edit with a 32,769-byte resource fork, rejection of an oversized replacement, and byte-for-byte readback. A later 0.5.0 test on the physical iMac exercised all 57 tools over HTTP. It exposed a dropped activation reply after SimpleText exited and a missing-parent error in `wait_for_file`.

See the [test history](verification-history.md) for package checksums and observations from 0.4.9 and earlier.
