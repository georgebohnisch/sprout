# Historical mutual TLS lab on Mac OS 9

For the current application see [Classic MCP setup and client trust](classic-mcp.md#client-trust). The client certificate requirement here applies to the old test build.

This page records the first HTTPS milestone at `52da78f`. The [expanded build](native-extensions.md) now has 38 tools, with updated measurements and file, window and system operations. The setup and security requirements below apply to both builds.

**SecureMac served all 30 tools directly to an MCP client in a disposable Mac OS 9.2.1 guest.** One PowerPC application handles TCP, TLS 1.3, HTTP, JSON-RPC, the Toolbox operations, file forks and PNG compression. Python and Node are independent test clients on Vega. No Python interpreter, translation server or shared folder is involved in guest requests. ToolTarget is a test fixture, never a server dependency.

This is a **QEMU-only build**. Keep it in private scratch. It requires a fresh key disc at each cold boot, the guest's lab IP and the QEMU forwarder. Do not deploy it to AFP, use it on a physical Mac, expose a guest port on the LAN or connect a public tunnel. The original [paired system](design.md) remains independent.

```text
MCP client on Vega → https://127.0.0.1:19862/mcp → QEMU restricted TCP forward
                  → Mac OS 9 Open Transport → SecureMac (TLS terminates here)
```

## Access and limits

* The [launcher](../tools/secure-qemu.sh) runs only a standalone read-only disk clone under `-snapshot`. Restricted IPv4 user networking forwards one loopback port. QMP uses a private Unix socket. The HTTPS app binds specifically to `10.0.2.15` and checks the forwarded peer address. These are isolation checks. Client identity comes from mutual TLS.
* Each run creates a separate private directory, CA, one-day server and client certificates, negative-test clients and 16 KiB of host CSPRNG input. Only the server private key crosses into the VM. The application CD and executable contain no keys. A separate boot-specific HFS CD provides the server identity, CA certificate, expected public client certificate, UTC boot epoch and one-use input for the PSA random generator. Never save or resume a guest snapshot or reuse the key image. A copy would duplicate key and random generator state.
* [Startup](../native/secure/identity.c) checks the certificate/key pair, ejects the disc and confirms the key file's volume is absent. The QMP test driver then detaches the image from QEMU and unlinks it before sending **Allow Control**. The app starts listening only after local foreground approval. Quit revokes approval and closes the endpoint. The session limit is 54,000 guest ticks (about 15 minutes). The launcher removes the private run directory on normal exit. A host crash can leave ignored scratch files. Never distribute them.
* [Mbed TLS 4.1.2](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-4.1.2) and its bundled TF-PSA-Crypto are built for PowerPC. The [TLS handler](../native/secure/https.c) requires TLS 1.3, ephemeral key exchange, ChaCha20-Poly1305 with SHA-256, required client verification and an exact match to the one pinned client leaf. Both endpoints use P-256 signing keys. The client checks the run CA and IP subject alternative name. There is no bearer fallback, session resumption, 0-RTT or reuse of the paired protocol's keys. The clock uses the host boot epoch plus guest ticks. No tick count, pointer movement or Toolbox PRNG supplies entropy.
* The [router](../native/kit/schema.c) checks both live TLS state and local approval. A request cannot set either. The offline fixture entry point is excluded at compile time. All enabled tools share one authorization level. Approving the test client gives it broad control of the whole guest, including reading and writing files and launching executable code. This requires a trusted client and disposable machine. Path filters alone cannot contain an authorized desktop controller.

## Protocol and resource budget

The server accepts length-framed HTTP/1.1 POST requests to `/mcp` with an exact Host header. Browser Origin headers, bearer credentials, request compression, request chunking and ambiguous lengths are rejected. The supported protocol paths are [2025-11-25](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports) initialization and [2026-07-28](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http) discovery. There is no server-initiated stream or application session ID. A client should treat a lost response to an action as an unknown outcome and inspect state before trying it again.

| Budget | Behavior |
| --- | --- |
| PowerPC app | `SIZE` requests 1,536 KiB preferred, 1,024 KiB minimum. MacBinary file 533,120 bytes with a 532,356-byte data fork and 428-byte resource fork. |
| HTTP and JSON | One active connection and one request at a time. Up to 4 KiB of headers and 48 KiB of body, parsed in place with a 50 KiB arena. No pipelining support. |
| Output | HTTP chunks coalesced into TLS writes of at most 4 KiB. The last HTTP chunk is sent only for a complete, authorized result. Small tool replies fit in one TLS record. No full-screen buffer. |
| Connection | An explicit `Connection: keep-alive` permits up to 16 consecutive successful requests. About one second idle between requests, ten seconds for handshake, five seconds for reading a request or writing a record and two minutes overall per connection. Timing uses guest ticks. The event loop yields between blocks. |
| Files | Ordered 32 KiB blocks, one pending upload for the pinned client, up to 128 MiB combined forks. Incomplete uploads use temporary guest disk space across HTTPS requests. Cleanup runs on a new offset-zero upload, transfer failure where staging cannot continue, two minutes of inactivity or shutdown. A wrong offset leaves the expected block pending. |
| Screen and input | Only capture requested pixels. Use a crop and `step` 2 or 4 for previews. Window/menu sampling can retry twice while the same app remains in front. Input actions never retry automatically. |

The [native tool contract](native-tools.md#file-contract-without-a-host-exchange-folder) applies here. `list_targets` is one local Mac. A client supplies or consumes the bytes of `upload_file` and `download_file`. A filename is a label, never a host path. Prefer MacBinary when transferring classic applications. Read and write source as Mac Roman with newline conversion.

## Reproduce on Vega

Work in `classic-mcp-native`. Use the [lab prerequisites](native-lab.md#reproduce-the-test), the existing Retro68 PowerPC prefix, zlib source and read-only standalone clone from the [offline setup](native-tools.md#reproduce-on-vega). Do not run QEMU in an old working directory. The shell scripts default to reading the toolchain from the paired checkout. Set `RETRO68` and `RETRO68_SOURCE` if these live elsewhere. Use the verified yyjson archive, OpenSSL with P-256 support, QEMU, hfsutils, jq, CMake and Ninja.

Fetch the official Mbed TLS release archive **on the build host only** if needed. The build checks SHA-256 `392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126` before extraction. The release contains TF-PSA-Crypto. The verified archives, build outputs and SDKs stay under ignored scratch.

```sh
umask 077
mkdir -p scratch
test -f scratch/mbedtls-4.1.2.tar.bz2 || curl --proto '=https' --proto-redir '=https' -fsSL \
  https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-4.1.2/mbedtls-4.1.2.tar.bz2 \
  -o scratch/mbedtls-4.1.2.tar.bz2
tools/secure-build.sh
tools/secure-unit.sh
tools/kit-test.sh
tools/secure-qemu.sh
```

In a second terminal in the same checkout, use Node 22 with `@modelcontextprotocol/client@2.6.0` installed in `scratch/sdk` and a Python test environment with `mcp==1.30.0`, httpx, jsonschema and Pillow. The QMP screenshots are local checks of the disposable guest. Keep them private.

```sh
export NATIVE_SECURE=1
py=../classic-mcp/.venv/bin/python
node tools/native-qmp.mjs status screen
# Check scratch/secure/check.png. Only press Return once Disk First Aid shows Done.
node tools/native-qmp.mjs return
# Wait for Finder to finish restoring windows, then verify the selected CD and app.
node tools/native-qmp.mjs close-windows select-cd open select-secure screen
# Only open SecureMac on MCP TLS. Wait for Allow Control and the key disc ejection.
node tools/native-qmp.mjs open screen
node tools/native-qmp.mjs detach-keys media
lsof -nP -a -p "$(cat scratch/secure/lab.pid)" -i
"$py" -IB tools/secure-test.py off
# Explicit approval in this test VM only. Equivalent to choosing Allow Control.
node tools/native-qmp.mjs allow
"$py" -IB tools/secure-test.py guards
"$py" -IB tools/secure-test.py tools
"$py" -IB tools/secure-test.py transfer
node tools/secure-sdk.mjs --soak --reuse
node tools/secure-sdk.mjs --soak
"$py" -IB tools/secure-test.py stop
# Confirm Finder is frontmost, then shut down the guest.
node tools/native-qmp.mjs power-key return
unset NATIVE_SECURE
```

Wait for the launcher to exit. The `off` test checks for no TLS handshake while QEMU itself still owns the forwarded port. The `stop` test sends Command-Q during a partial request. A relaunch without rebooting has no key medium and must leave the server off.

## HTTPS milestone results on Vega, December 22, 2026

QEMU 11.1.3 ran mac99 with PMU, an emulated sungem adapter, 96 MiB RAM and a 1024 × 768 display. Results apply to this emulator and build, with no measurement on physical hardware.

| Check | Result |
| --- | --- |
| Python SDK 1.30.0 | Three consecutive passes of 30 tools through HTTPS, 52 calls each. Each run included the synthetic window and input acknowledgements, full pixel checks of a black and white crop at steps 1, 2 and 4, clipboard round trip, text and both file forks. |
| TypeScript SDK 2.6.0, Node 22.17.1 | Modern discovery, 30 unique schemas, target list, ping and real OS version. With connection reuse, 100 timed about calls took 16.4 ms median and 70.3 ms p95. Seven connections including setup. With a fresh connection per call, 83.7 ms median and 100.8 ms p95. The guest reported 1,732 KiB of free heap at each sample. This is not a peak-memory measurement. |
| Multi-connection file transfer | Matched 1,081,728 MacBinary bytes including the resource fork. Measured 1,310 KiB/s upload and 1,613 KiB/s download for this synthetic file. |
| Failures | No TLS before approval or after quit. Rejected plaintext, TLS 1.2, absent certificate, untrusted client, a second valid client from the same CA, Origin, wrong Host and bearer. The client rejected an untrusted server and wrong hostname. A partial request timed out with HTTP 408. Command-Q interrupted another without a tool reply. |
| Isolation and regressions | QMP and lsof showed one loopback listener only. Key media were detached before approval. The network-free ToolBench passed all 30 tools and 16 checks. The HTTP guest passed 98 checks including denials of the other 28 tool names on both revisions. Both native host suites passed with ASan and UBSan. All 15 paired tests passed. |

The milestone `scratch/secure/SecureMac.bin` SHA-256 was `da1744092f06efad5c71a5966bbbf9f16964829cfdd6fac93fb514eebe78c49c`. Rebuilds may differ. Early runs found an occasional failed read of foreground windows after input and a slow close with the Node client. The final run includes bounded read-only retries and drains leftover encrypted close data before closing Open Transport.

## Before deployment

* Provide trusted entropy and UTC, secure per-device provisioning and key storage, revocation and rotation, real certificate names, discovery across DHCP changes and a policy for who can grant access. Remove the test disc workflow only after equivalent safeguards exist. Review the OS 9 trust boundary and memory budget on hardware. The full 15-minute timeout was not timed in this run.
* Test authentication and routing in each actual client. The two official SDK tests used explicit per-client TLS configuration. They establish protocol interoperability only. [Claude remote connectors](https://support.claude.com/en/articles/11175166-get-started-with-custom-connectors-using-remote-mcp) originate in Anthropic's cloud. [ChatGPT custom MCP connections](https://help.openai.com/en/articles/12584461-connecting-custom-mcp-servers-in-chatgpt) require a reachable endpoint or a supported tunnel. Neither signed-in product was configured or verified to present this lab certificate. No Internet route, tunnel or public endpoint was created.
* Preserve the upstream license notices for [Mbed TLS](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-4.1.2), TF-PSA-Crypto, yyjson, zlib and the [existing project dependencies](credits.md) before distributing any binary.
