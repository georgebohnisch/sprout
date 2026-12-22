# Historical Classic MCP mutual TLS build

This record describes commit `9b98bb4` and its predecessors. Use that revision for its scripts, enrollment and update instructions. For the current application see [Classic MCP for Mac OS 9](classic-mcp.md). Do not mix these credential formats.

This was the hardware test build of the [38-tool server](native-extensions.md). One PowerPC application terminates TLS, speaks MCP and makes the Toolbox calls. The program on Vega is a direct MCP client. AFP is only used to deliver the app and its sealed enrollment. You can unmount it after copying.

## Updating an existing installation

Quit the historical app on the iMac. Keep `MCP Identity` in its current local folder and leave the `MCP TLS` receipts in Preferences alone. Move the old **application only** to a backup folder. Copy the historical application from **Shared → classic-mcp → Pink Update** into the original local folder. Use the same unlock code. The update contains no enrollment material. If Finder loses the resource fork, expand the supplied MacBinary locally with StuffIt Expander.

### Preferences

![Native startup preference](legacy-preferences.png)

Use **Edit → Preferences…** (Command-comma). **Launch at startup** is off by default. A click or Space changes the setting immediately. Done, Return or Command-W closes the window. Startup opens the historical app with sharing off. It does not grant remote access.

The [startup code](../native/classic/startup.c) uses FindFolder for the active System Folder’s Startup Items and creates a [Finder application alias](https://dev.os9.ca/techpubs/mac/Toolbox/Toolbox-459.html) for the installed application. An alias is built and checked in Temporary Items before a same-volume move. The checkbox reads the actual folder, including renamed items. It checks the alias flag, ownership resource, file IDs and target using a quick [Alias Manager search](https://leopard-adc.pepas.com/documentation/mac/pdf/Files/AliasManager.pdf) without mounting volumes or showing dialogs. It refuses to delete an unrelated, manually created, duplicated, unresolved or replaced item. Review conflicts in Finder. Turn startup off before replacing a copy of the application and enable it again after the update. Use a permanent local disk. Inspection is limited to 512 entries and 32 KiB per candidate resource fork.

**Three-boot regression.** Use `tools/pink-qemu.sh startup` with an isolated read-only clone. This uses one new writable overlay across three cold boots and discards it on exit. Copy the app to the guest disk. With the local copy open, use `preferences`, `toggle-startup`, `close-preferences` and `screen` in the QMP driver or the Finder UI. Confirm a same-name dummy file remains intact. Move that dummy aside, enable startup, rename the containing folder and shut down normally. On boot two confirm startup, no listener until approval and authenticated tools. Turn startup off, verify the application remains and shut down again. On boot three confirm Finder opens alone.

At the startup milestone these checks passed in OS 9.2.1. The real checkbox created one `adrp/McPk` alias with Finder flag 0x8000, empty data and a 552-byte resource fork. Finder followed the renamed folder on boot two. All 38 tools passed after consent. Unchecking removed only the alias and left the 625,726-byte application intact. Boot three stayed at Finder with no TLS service. MacBinary SHA-256 `6b53fa7d0d54f4364819bd9f00167a43a6a358fc82677b5376be6a1a33aaf94b`.

### Server Status and Request Log

![Historical app status window on Mac OS 9](legacy-status.png)

The 326 × 96 content area leaves space for other applications at 640 × 480. Green means **Sharing On**. The light always has a text label. The address and port identify this Mac. Requests and Errors count the entire run, including denied connections. **Stop & Quit**, Command-Q or the status close box ends sharing. Leaving the app open leaves control enabled until you stop it or the network check fails.

![Request Log showing the peer address and full MCP tool names](legacy-request-log.png)

* The app opens the log when sharing first starts. **Hide Log**, the log close box and Command-W leave the server running and recording requests. Use **Show Log** or Window → Request Log (Command-2) to see it again. Command-1 selects the status window.
* Each row shows the Mac's local 24-hour time, the IPv4 peer reported by Open Transport, the MCP method or exact tool name, and the result. Proxies and QEMU forwarding can change the peer the Mac sees. The address does not come from an HTTP header. Widening the window reveals the request body length in bytes. A dash means the length isn't available or there's no body.
* **Running** changes in place to **OK**, **Error** (tool failure), **Invalid** (bad request), **Denied** (access refused) or **Failed** (transport failure). A connection that fails before a method is known can only show a generic label such as TLS handshake. The client can send multiple requests on one TLS connection. Idle socket closure creates no row.
* Use the scroll bar, arrow keys, Page Up, Page Down and Home to review earlier rows. End resumes following new requests. **Clear Log** or Command-K clears completed entries. A running request and the session totals remain. The images above are from an isolated test with deliberate rejections.
* The [log](../native/classic/activity.c) overwrites the oldest entry after 128 records. Its fixed array occupies 1,536 bytes plus a few counters, independent of request sizes. It stores numeric fields and uses the server's own tool catalog for names. Only visible rows are formatted. Automatic redraws are limited to five per second. No file is created. Quitting clears the history. No arguments, free-form client strings, file paths, typed text, clipboard data, credentials or response bodies are logged.

## First run

1. On Pink Mac, quit any previous control app. Copy the historical application and **MCP Identity** together from **Shared → classic-mcp → Pink HTTPS** to a new folder on the local hard disk. If Finder sees a document, decode the supplied MacBinary locally with StuffIt Expander. Keep the identity beside the decoded app. Treat the share and the delivery of the executable as trusted.
2. Check Date & Time and the time zone on both Macs. Launch the historical app on the local disk. On Vega, open `~/Library/Application Support/Classic MCP Native/Pink Mac/Unlock Code.txt` privately. If the original was separately recovered from version history, use `Verified Unlock Code.txt` in the same folder instead. Run `node tools/pink.mjs audit` to verify the selected file without showing the code. Type all eight groups into the historical app and press Return. Spaces are optional. Escape clears the field. There is no time limit on typing the code or on the subsequent approval prompt.
3. **Allow Control** gives the holder of the Vega client key access to the entire desktop, files, applications, input and clipboard. The window must be in front. Click the button or use Command-L after unlocking. Bring the app forward and use **Stop & Quit** or Command-Q to end the session. Approval has no automatic expiry. Per-connection deadlines, explicit tool waits and cleanup of abandoned uploads still apply. Unlocking is required on every launch.
4. Read the IPv4 address in the app. On Vega, from `classic-mcp-native` with Node 22 and the [SDK setup](native-https.md), run the following commands. Substitute the **current** address shown by the historical app for the example.

```sh
node tools/pink.mjs audit
node tools/pink.mjs check 192.168.86.123
node tools/pink.mjs check
```

`audit` verifies the local profile offline. `check` negotiates MCP over TLS 1.3, checks discovery of 38 tools and calls only `classic_mac_ping`. The first successful explicit check saves the route on Vega. A check without an address uses that route. No scan, system DNS edit, global CA install, on-device Python runtime or HTTP fallback is involved. A failed check does not replace the saved route.

### When DHCP changes the address

The URL stays `https://pink-mac.home.arpa:19862/mcp`. The client supplies that DNS name to TLS and HTTP and resolves it to the requested socket address **inside the client**. The certificate contains that DNS SAN and no IP SAN. Both endpoints check the CA and the exact opposite leaf. This separates the reference name from routing in accordance with [RFC 9525](https://www.rfc-editor.org/rfc/rfc9525.html#section-6). The name uses the [home network namespace](https://www.rfc-editor.org/rfc/rfc8375.html). It does not register itself with local DNS.

* If Pink Mac gets a new address, rerun `check` with that address. No certificate replacement or rebuild is necessary. The address update is manual. If the address changes during sharing, the app checks the interface about once a second while yielding and stops the listener on a mismatch or lookup error. The app stays open. Verify the network and choose **Allow Control** again.
* Use one trusted private network. The listener binds the current private IPv4 interface and accepts peers in the same /24 only. Never forward the port through a router or publish a tunnel to it.
* A web browser or a generic connector given just the URL lacks the route, private CA and client credentials. The tested client is the official TypeScript SDK with per-client TLS options at the archived revision. No desktop or cloud registration is part of this build.

## Provisioning and recovery

The following are **one-time maintainer steps**. Skip them for an existing provisioned Mac. Use a trusted Vega account. Build prerequisites are the [secure build dependencies](native-https.md), the sibling Retro68 tree and the SHA-512-checked Monocypher 4.0.3 archive used by the paired project. The issuer was tested with Homebrew OpenSSL 4.1.0. It requires support for `-not_before` on both `req` and `x509`.

```sh
tools/pink-build.sh
node tools/pink-issue.mjs pink
node tools/pink.mjs audit
node tools/pink-stage.mjs preview
# Only with the intended Shared volume mounted and a new destination
node tools/pink-stage.mjs stage
node tools/pink-stage.mjs verify
```

For an **application update** after a build, run the following commands instead. The update path does not read Vega’s device profile. Preview uses a private scratch directory. The share commands require the intended Shared volume and refuse to overwrite an existing update.

```sh
node tools/pink-stage.mjs preview-update
node tools/pink-stage.mjs update
node tools/pink-stage.mjs verify-update
```

* The issuer refuses to overwrite the private profile. It creates fresh P-256 keys and a dedicated issuer. The server and client leaves have separate usage extensions. Validity begins a day before issuance to accommodate modest clock differences and ends 365 days after issuance. The issuer key and temporary unsealed server key are unlinked after issuance. The client private key and unlock code remain in private files on Vega. Protect the account, storage and backups. OS file deletion does not guarantee secure erasure.
* Only the app, MacBinary fallback, authenticated ciphertext, instructions and notices are staged. The staging tool refuses to overwrite an existing folder. It compares both forks byte for byte and reads back Finder type and creator. The unlock secret is 16 random bytes encoded as hex. Keep it off the share and out of chat. Mac OS 9 has no application isolation suitable for protecting secrets against another application on the same machine. Use trusted software and hardware. The encrypted file does not authenticate the executable itself.
* `MCP Identity` contains the original eight-byte format marker, a fresh 12-byte nonce, a 16-byte tag and IETF ChaCha20-Poly1305 ciphertext. The marker is authenticated. The key is the first 32 bytes of BLAKE2b-512 of the uniform unlock secret. The plaintext holds a random receipt ID, receipt authentication key, four length-prefixed DER values (CA, server certificate, client pin and server key), and 256 independent 256-byte CSPRNG inputs. The guest authenticates with Monocypher before starting PSA. It clears the code and in-memory envelope. Mbed TLS uses the Mac's date, signed GMT offset and a per-run tick baseline for certificate validity.
* Each authenticated unlock reserves one slot in a profile-specific `MCP TLS …` receipt under System Folder → Preferences. The app verifies the previous tail, appends an authenticated record, closes, flushes and reopens it before seeding the DRBG. A bad tail, failed write or exhausted pool stops startup. Clock and ticks supply only additional context. There is no fallback entropy source. See the [Mbed TLS seed guidance](https://mbed-tls.readthedocs.io/en/latest/kb/how-to/how_to_integrate_nv_seed/).
* **Do not clone, truncate, restore or delete receipt state.** An absent receipt looks like first use. A restored valid older receipt cannot be reliably distinguished from current state on OS 9. Use a fresh enrollment after a restore or reinstall. The profile supports at most 256 unlocks. An accepted code can consume a slot even if certificate or listener setup later fails.
* For key loss, compromise, expiry or exhaustion, quit the app, retire the old identity on the Mac and the old staging folder, privately archive the old profile outside its active path, then issue and transfer a new profile. Never reuse old credentials to reset the counter. There is no online revocation service. An old copy of the application with its old identity will still trust its old client until removed or expired.

### Troubleshooting

| Display | Action |
| --- | --- |
| Check the code and MCP Identity | Check all eight groups and that the matching file was copied in binary form. |
| -201 | Put the app and `MCP Identity` in the same local folder. |
| -202 or -203 | Check Preferences write access or arrange a fresh enrollment. Leave the receipt intact. |
| -204 or -205 | Check both clocks, time zones and the certificate validity reported by `audit`. |
| Could not start sharing | Check TCP/IP and private IPv4 configuration. |
| Vega connection failed | Confirm approval, displayed address and same /24. Use the dedicated client and the matching profile. |

## Reproduce the disposable tests

Use a standalone read-only `scratch/os9.qcow2` clone. The test uses restricted QEMU networking, one TCP forward on `127.0.0.1:19862`, no host file share and a private QMP socket. `move` boots two snapshots in sequence with the **same certificates** and separately sealed random pools. The second boot follows clean guest shutdown of the first. All test key material is generated under ignored private scratch and removed at normal exit.

```sh
tools/pink-build.sh
tools/pink-qemu.sh move
```

From another terminal, wait for Disk First Aid to finish on each boot, press Return if needed and wait for Finder. The QMP helpers read only the current disposable unlock code.

```sh
export NATIVE_PINK=1
node tools/native-qmp.mjs status screen
node tools/native-qmp.mjs return
# Wait for Finder
node tools/native-qmp.mjs close-windows select-cd open select-pink open bad-code screen
node tools/native-qmp.mjs unlock screen
node tools/pink-boundary.mjs closed
node tools/native-qmp.mjs allow-pink screen
node tools/pink.mjs check --lab
node tools/pink-boundary.mjs live
tools/pink-unit.sh
node tools/native-qmp.mjs quit-app
node tools/pink-boundary.mjs closed
# Optionally relaunch and unlock again before shutdown
node tools/native-qmp.mjs power-key return
```

### Request log regression

Use the isolated guest only. The firmware starts at 640 × 480. If the saved Mac OS Monitors preference restores another resolution, choose 640 × 480 in the guest Control Strip. After approval, run the following in the second terminal before quitting. The optional `--workflow` test uses a new synthetic folder on the disposable untitled volume and starts with SimpleText closed.

```sh
tools/secure-unit.sh
tools/kit-test.sh
export NATIVE_PINK=1
node tools/native-qmp.mjs status-window
node tools/pink-ui-test.mjs --workflow
node tools/native-qmp.mjs show-log oldest screen
node tools/native-qmp.mjs newest screen
node tools/native-qmp.mjs clear-log screen
node tools/native-qmp.mjs close-log status-window
node tools/pink.mjs check --lab
```

To check the old prompt limits, use `node tools/native-qmp.mjs unlock-first screen` in place of `unlock` after the bad-code test. Wait at least 125 seconds, confirm the eight masked digits remain, then run `node tools/native-qmp.mjs unlock-rest screen`. Leave the approval screen open another 125 seconds and check the listener is closed before allowing control.

For a long-running check, record the guest uptime from a heartbeat, keep the same approval for more than 900 seconds and repeat the ping. Check that the history rolls over, hiding the log keeps collecting, and clearing during a wait keeps only the running entry. Quit and verify `node tools/pink-boundary.mjs closed` before powering off.

### Request log test results

The new UI passed a 38-tool SDK run in Mac OS 9.2.1 at 640 × 480, including synthetic SimpleText input, saving, window inspection and a byte-identical two-fork round trip. The guest reported 1,715 KiB free before and after 144 pings. The sanitizer test covered 10,000 messages, invalid calls, all tool names, rollover and clearing during a call. Verified missing and alternate client certificate rejection, refusal before consent and after Stop & Quit, and both startup pauses beyond 120 seconds. The same approval still served a ping 929 guest seconds after the first heartbeat in the long-running test. That build preceded the final drawing and method-label refinements. The final request log build passed the 38-tool workflow again. MacBinary SHA-256 `4c4d3587fed51b6404219200ee6403bba82032a4c1ebc51b02f76a5367c0aa6b`. The earlier physical results below refer to the previous interface.

### Vega evidence, December 22, 2026

* Mac OS 9.2.1, 96 MiB. The PowerPC app displayed `10.0.2.15` then `10.0.3.15`. The same pinned TLS client and server leaves worked on both subnets. Vega's actual TCP destination in these tests was always its loopback forward. Client-side private-IP resolution was tested separately without connecting to LAN hosts. A live lease renewal during a session remains untested.
* SDK 2.6.0 on Node 22.17.1 discovered all 38 schemas on protocol 2026-07-28, pinged and read the guest OS version. Missing and alternate same-issuer client certificates failed. An incorrect HTTP Host returned 403. Checks before consent and after quit failed closed. An incorrect local unlock did not consume a slot. A relaunch on the same snapshot showed the counter drop from 255 to 254. The [38-tool functional suite](native-extensions.md) was previously run on the separate lab profile.
* ASan and UBSan exercised enrollment parsing, wrong code, truncation, modified ciphertext, 256 slots and receipts. `tools/secure-unit.sh` passed 38 schemas and 16 invalid arguments. `tools/kit-test.sh` and the 15 paired Python tests passed. A separate default build retained the key-disc profile. The OS disk remained identical to the original.
* Staged MacBinary SHA-256 `38e8ff63e7aead303c9dad1daf12ed019b91202cb87d1d3c9cac1e7aa9d0ec39`, 608,256 bytes. Finder application `APPL/McPk` with 607,562 data bytes and 428 resource bytes. The hardware profile passed offline verification. The following section records the separate hardware tests.

### Physical iMac, December 22, 2026

The historical app served all 38 tools on a physical Mac OS 9.2.1 iMac. The machine reported a PowerPC 750 at 333,333,330 Hz, 512 MiB of RAM and a 640 × 480, 32-bit display. The staged executable matched the MacBinary digest above. The tests used the official TypeScript SDK 2.6.0 on Node 22.17.1, MCP 2026-07-28, TLS 1.3 and the dedicated per-device credentials. The iMac was the only MCP server. A live socket check showed Vega connecting from an ephemeral port to TCP 19862 on the iMac. Each client process exited after its test. Vega had no Classic MCP listener, bridge or PowerPC emulator running.

The following groups cover the live catalog, omitting the common `classic_mac_` prefix. Checks ran in several sessions during a single local approval. They used a fresh test folder and documents, with explicit permission to replace the clipboard. Do not run the disposable QEMU suite or its credential tests against a physical device.

| Tools exercised | Observations |
| --- | --- |
| `list_targets`, `ping`, `heartbeat`, `get_about`, `get_system_info`, `get_volumes` | Single local target, pong, foreground state, hardware and mounted volume checks. |
| `screenshot` | Decoded PNG crops of the server and the SimpleText note. Compared steps 1, 2 and 4. |
| `list_processes`, `launch_app`, `activate_app`, `open_document`, `send_appleevent`, `quit_app` | Verified SimpleText was initially closed. Launched by creator, switched foreground, opened the synthetic document and confirmed normal exits using both quit operations. |
| `list_windows`, `get_front_window`, `wait_for_window`, `wait_for_dialog`, `get_window_controls`, `list_menus`, `get_menu_items`, `menu_select` | Checked title, owner and bounds before input. Detected no dialog, opened Find via Edit, detected the dialog and its four controls including Cancel, then dismissed it with Escape. Used File → Save. |
| `mouse_move`, `click`, `mouse_drag`, `type_text`, `key_press`, `set_clipboard`, `get_clipboard` | Verified pointer coordinates, exact typed lines on disk, accented multiline clipboard round trip, a drag selection copied via Command-C and a marker pasted at the clicked caret. Restored the test note, leaving a test message in the clipboard. |
| `create_folder`, `list_folder`, `search_files`, `write_text`, `read_text`, `upload_file`, `download_file`, `copy_file`, `rename_file`, `move_file` | Checked Mac Roman, line endings, scoped search, no-overwrite refusals and same-volume operations. A 66,176-byte three-block MacBinary fixture with 65,537 data and 326 resource bytes matched byte for byte, including after copy and a rename-aware comparison after moving. |

SimpleText saved a 63-byte text fork and a 332-byte resource fork. After the second save the text and style payload matched the first save. Four bytes in the resource map changed. Two successive downloads after the last save matched exactly. Both saved MacBinary headers passed CRC validation.

**App switching.** Two initial follow-up reads hit a socket reset, once after launching SimpleText and once after opening a document. Both actions had completed. A foreground check also stopped input when focus changed. The Vega client now requests `Connection: close` for app launches, activation, open-document requests, quit and explicit Apple events. The next call makes a fresh mutually authenticated connection. No action is replayed. Immediate follow-up requests passed in three subsequent launch/open cycles. No guest rebuild was needed.

**Measurements.** Three passes over a 480 × 156 crop of the historical app window produced the following medians. These are local measurements of one view. Content affects PNG size. Byte counts exclude base64 and HTTP/TLS framing.

| Step | Output | PNG bytes | Median client time |
| --- | --- | ---: | ---: |
| 1 | 480 × 156 | 6,537 | 79 ms |
| 2 | 240 × 78 | 2,042 | 37 ms |
| 4 | 120 × 39 | 644 | 21 ms |

A separate 32-call heartbeat run including connection renewals had a 17 ms median, 282 ms p95 and 289 ms maximum. All samples reported 1,117 KiB of app heap free. A three-block upload took 282 ms and its first download took 186 ms. Opening an app, accessing a modal dialog or transferring focus can take seconds. Actual Claude and ChatGPT client registration and a live DHCP change on hardware remain untested.
