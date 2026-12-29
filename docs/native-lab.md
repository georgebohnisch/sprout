# Historical two-tool HTTP lab

> This page describes the isolated first experiment. See [Classic MCP for Mac OS 9](classic-mcp.md) for the current standalone server and the [current test procedure](classic-mcp.md#reproduce-the-qemu-test).

This page records the two-tool HTTP baseline at `b0a3b63`. The [native 30-tool port](native-tools.md) has since passed offline tests in a separate PowerPC app. The HTTP permission set remains unchanged. The [separate HTTPS lab](native-https.md) now supports authenticated access to the 30 native tools in QEMU.

**One PowerPC application served MCP directly on Vega.** Two independent SDK clients discovered the same two tools in Mac OS 9.2.1 and called them over Streamable HTTP. The first client ran entirely in Node.js. The guest handled TCP, HTTP, JSON-RPC, the tool catalog and replies. No host process translated requests. The optional Python program is a second test client.

This is a **QEMU-only experiment**. The standalone app has no screen, input, clipboard, file, application control or pairing code. The original [paired implementation](design.md) continues to provide those features.

## What ran

```text
MCP client on Vega → 127.0.0.1:19861 → QEMU TCP forward → 10.0.2.15:19861
                                                       NativeLab /mcp
```

The URL for the client is `http://127.0.0.1:19861/mcp`. Both tools take an empty object. The table uses the current short names. At `b0a3b63` the names had a `classic_mac_` prefix.

| Tool | Result observed in the guest |
| --- | --- |
| `ping` | `pong` |
| `get_about` | Text plus `{"os":"9.2.1","ramKiB":98304,"ticks":5208}`. The next call returned 5,224 ticks. The code reads Gestalt and TickCount on each call. |

### Verification on Vega, December 21, 2026

The test booted a private copy of a Mac OS 9.2.1 disk on QEMU 11.1.3, mac99 with PMU, sungem and 96 MiB of RAM. The app launched in Finder from a read-only HFS disc on a headless VM. QMP was used to operate the guest UI and inspect the network. The test clients only talked to the HTTP endpoint.

| Test | Observed result |
| --- | --- |
| Official TypeScript client 2.6.0 on Node.js 22.17.1 | Negotiated `2026-07-28` in automatic mode. `server/discover`, `tools/list` and both `tools/call` requests returned HTTP 200. The test fails on legacy fallback. |
| Official Python SDK 1.30.0 | Negotiated `2025-11-25` with `initialize`. `notifications/initialized` returned 202 with no body. Protocol ping, discovery, tool ping and two about calls succeeded. |
| Repeated requests | 100 consecutive about calls with the TypeScript client, each on a fresh TCP connection. Median 33.4 ms, p95 35.6 ms, ticks 4,985 to 5,183. One local QEMU run. Physical hardware performance is unknown. |
| Independent HTTP tests | 40 passed. Coverage includes fragmented writes, escaped IDs, missing and incorrect tickets, Origin, Host, duplicate lengths and keys, unsupported encodings, version negotiation, routing mismatches, denied control requests and recovery after a read timeout. |
| Local consent and shutdown | With the app open, a valid client got no HTTP reply before **Start Demo**. Command-Q during a partial request terminated the connection without a response. A new request failed after quit while QEMU was still up. An ordinary quit and an interrupted quit both allowed immediate relaunch, each requiring fresh approval. |
| Isolation | QMP `info usernet` and macOS `lsof` agreed on one IPv4 listener owned by QEMU on `127.0.0.1:19861`. Mac OS shut down via the guest power key and confirmation. QEMU exited, the PID file, QMP socket and TCP listener disappeared, `qemu-img check` passed and `cmp` matched the original disk. |

An earlier build returned Open Transport error `-3150` on rapid relaunch. The fix negotiates `IP_REUSEADDR` before binding and checks the returned option, address, port and listener queue. See [Apple Q&A NW28](https://leopard-adc.pepas.com/qa/nw/nw28.html).

### Build and history

The sibling repository `classic-mcp-native` is local. Its `codex/archive-paired-python` at `ee8f4a2` contains 31 byte-compared source and documentation files from the original uncommitted checkout. Private state and media were excluded. Branch `codex/native-os9-mcp` adds the native server and tests in `894b270`, modern discovery and SDK validation in `12b0063`, and the tested relaunch fix in `3a507bd`. The paired host, guest and tests are unchanged.

The final app is `APPL/McLb` with 211,599 data bytes and a 428-byte resource fork. Its MacBinary file is 212,352 bytes. The private test CD is `scratch/native/lab.iso`. Each build generates a fresh lab ticket, so binary bytes change across builds. Keep the entire scratch directory private, including `NativeLab.bin`, the CD, the compiled objects and `lab.token`. Never stage this build on AFP.

## How it stays small and isolated

* [The native build](../native/CMakeLists.txt) links only the lab sources, yyjson and Mac runtime libraries. [The UI](../native/main.c) starts with no listener and gives control back to Mac OS through `WaitNextEvent`. It waits up to ten ticks between idle polls, then one tick during activity. No background capture runs.
* [Open Transport](../native/transport.c) handles one connection at a time. The [SIZE resource](../native/lab.r) requests 384 KiB preferred and 256 KiB minimum. Peak usage was not measured. A 50 KiB static arena serves the in-place JSON parser and ID encoder. Request headers and body have separate 4 KiB limits and a response body has 2 KiB. The read deadline is 180 guest ticks.
* [The launcher](../tools/native-qemu.sh) uses `-snapshot` with a standalone, read-only clone. The network is restricted user mode with IPv6 off, one explicit loopback forward and no shared folder. QMP is a private Unix socket. The app requires the expected guest address and accepts only the QEMU forwarder at `10.0.2.2`. These checks cannot establish machine identity. The network isolation is essential.
* [The HTTP handler](../native/http.c) requires the exact loopback authority and a fresh build-specific bearer ticket even for discovery. A missing or wrong ticket returns 401. An Origin header or alternate Host returns 403. The bearer is embedded in the app and travels in plaintext inside this lab. Anyone with the image can extract it. No existing pairing secret is loaded. Do not use this transport on a LAN, in an internet tunnel or for private tools.
* [The protocol handler](../native/rpc.c) implements a narrow subset of [2025-11-25 Streamable HTTP](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports) and [2026-07-28 Streamable HTTP](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http). The newer path validates routing headers and request metadata and supplies private zero-TTL cache metadata for [discovery](https://modelcontextprotocol.io/specification/2026-07-28/server/discover) and listing. One HTTP/1.1 POST carries one length-delimited JSON-RPC message. Responses are single JSON bodies or an empty notification acknowledgement. No sessions, batches, chunked bodies, SSE, subscriptions or browser clients. An authenticated GET or DELETE returns 405.

## Reproduce the test

Use the experimental checkout. Tools used on Vega were Retro68 [a4a389c](https://github.com/autc04/Retro68/tree/a4a389c41e90b1095a40ccf13f28678b6cfbba86) with the PowerPC target, CMake, Ninja, hfsutils, OpenSSL, curl, jq, QEMU 11.1.3 and Node.js 22.17.1. The first build fetches [yyjson 0.11.1](https://github.com/ibireme/yyjson/tree/0.11.1) into scratch and checks its SHA-256 before extraction. The TypeScript SDK is a test dependency.

On Vega, start both terminals in the sibling checkout and select Node 22. The default shell used Node 18 during testing.

```sh
cd "$HOME/Developer/Repositories/classic-mcp-native"
export PATH="$HOME/.nvm/versions/node/v22.17.1/bin:$PATH"
node --version
```

1. Start with a stopped, standalone, bootable OS 9.2.1 qcow2 disk configured for Ethernet and DHCP. Check that it has no external data or backing file. On APFS the following creates an independent copy-on-write clone in a fresh checkout. The launcher requires a read-only clone. If the verified clone is already present on Vega, skip this step.

```sh
set -eu
umask 077
mkdir -p scratch
source_disk=../classic-mcp/scratch/os9.qcow2
qemu-img info --output=json "$source_disk" | jq -e '
  .format=="qcow2" and (has("backing-filename")|not) and
  (."format-specific".data|has("data-file")|not)'
test ! -e scratch/os9.qcow2
cp -c "$source_disk" scratch/os9.qcow2
chmod 400 scratch/os9.qcow2
qemu-img check scratch/os9.qcow2
```

2. With the VM stopped, build the app and install the test client locally. Existing matched copies of `lab.iso` and `lab.token` can be reused. The prefix below points at the original compiler installation for read-only use.

```sh
umask 077
RETRO68="$PWD/../classic-mcp/scratch/retro68-ppc" tools/native-build.sh
npm_config_cache="$PWD/scratch/npm-cache" npm install --prefix "$PWD/scratch/sdk" \
  --save-exact --ignore-scripts --no-fund --no-audit @modelcontextprotocol/client@2.6.0
QEMU_DISPLAY=cocoa tools/native-qemu.sh
```

3. Let any Disk First Aid check finish, choose **Done** if needed and wait for Finder to finish restoring windows. Open the **MCP Trial** disc, then **NativeLab**. Leave it at the prompt. In a second terminal, inspect the VM and optionally check that the app is still off. The Python probe uses an existing environment with `mcp==1.30.0` on Vega.

```sh
node tools/native-qmp.mjs status
lsof -nP -a -p "$(cat scratch/native/lab.pid)" -i
../classic-mcp/.venv/bin/python -IB tools/native-client.py --expect-off
```

4. Choose **Start Demo** or press Return. Run the first two commands for a complete demonstration without launching Python. The last command verifies the older MCP revision with a second SDK.

```sh
node tools/native-sdk.mjs --soak
node tools/native-wire.mjs
../classic-mcp/.venv/bin/python -IB tools/native-client.py
```

5. Choose **Stop & Quit** or press Command-Q. For the interrupted connection test, run `node tools/native-qmp.mjs quit-during-read` instead while NativeLab is frontmost. Recheck `--expect-off` while the VM remains up. Relaunching requires **Start Demo** again. When finished, quit the app, choose **Special → Shut Down** in Finder and wait for QEMU to exit. Headless users can send `node tools/native-qmp.mjs power-key`, verify the Shut Down dialog and send `node tools/native-qmp.mjs return`. Then check the disk and confirm that no listener remains.

```sh
qemu-img check scratch/os9.qcow2
test ! -e scratch/native/lab.sock && test ! -e scratch/native/lab.pid
! lsof -nP -iTCP:19861 -sTCP:LISTEN  # expect no rows
```

For headless runs, omit `QEMU_DISPLAY=cocoa`. `node tools/native-qmp.mjs screen` saves a private guest image in `scratch/native/check.png` for manual verification only. Once Finder is ready, send `close-windows select-cd`, verify the disc selection, send `open select-app`, verify NativeLab is selected and send `open`. Use `return` at the prompt. These are arguments to `node tools/native-qmp.mjs`. Avoid blind key sequences during startup. Restart the snapshot after rebuilding since swapping the CD at runtime proved unreliable.

## Physical Mac planning at the two-tool baseline

1. **Prove secure connectivity first.** Keep the paired version for real control. A standalone version needs an interoperable TLS server, trusted certificate provisioning and renewal, secure randomness and time, independent revocable authorization, visible consent and a stop control. Measure handshake and memory costs on the target machine. Test invalid certificates, revoked credentials and reconnects before adding private tools. Never reuse the paired transport's keys. If OS 9 cannot sustain these requirements, a separate trusted host would still be needed.
2. **Validate the actual client path.** [Claude Code](https://code.claude.com/docs/en/mcp) and [OpenAI's local MCP configuration](https://developers.openai.com/codex/mcp) document Streamable HTTP clients. Test URL, trusted certificate and authentication support in each intended product. [Claude remote connectors](https://support.claude.com/en/articles/11175166-get-started-with-custom-connectors-using-remote-mcp) connect from Anthropic's infrastructure. [ChatGPT desktop-only plugins](https://developers.openai.com/plugins/deploy/desktop-only) document a local stdio workflow. A cloud client cannot reach Vega's loopback address. [OpenAI's Secure MCP Tunnel](https://developers.openai.com/api/docs/guides/secure-mcp-tunnels) would require another process and separate evaluation. This test left Claude and ChatGPT settings untouched and used no tunnel or physical Mac.
3. **Port the tool behavior incrementally.** Keep the two tools as the initial test. The existing [30-tool catalog](design.md) includes host-side target selection and a host exchange directory. A single remote app cannot read a client computer's local paths. Specify client-mediated transfer using bounded chunks, preserve MacBinary forks and Finder metadata, and test interrupted staging. Keep credentials and destructive operations separate from read-only permissions.
4. **Budget for images and input.** At this milestone, the paired host made the PNG. The proposed standalone app needed a bounded scanline encoder and base64 output, with cropped, subsampled previews first. Measure latency, event-loop responsiveness and heap under repeated transfers. Reuse the tested Toolbox operations behind authorization, serialize control, and avoid retrying actions that could execute twice. Retest in QEMU before any separately approved hardware trial.
