# Historical offline tool tests

> For the standalone application see the [current catalog](../README.md#tools) and [file transfer contract](native-extensions.md#file-transfers).

On December 22, 2026, the native test app passed **30 tools and 16 extra checks on three consecutive launches** in a disposable QEMU guest on Vega. Each run required fresh local approval. This page records the offline baseline `native-tools-baseline` at `a39aafe`. The [first HTTPS experiment](native-https.md) exercised those same 30 tools through authenticated MCP clients in QEMU. The [paired prototype](design.md) was used on hardware at this stage.

| Component | Entry point | What it can do |
| --- | --- | --- |
| Original paired implementation | Original checkout or source baseline `ee8f4a2` | Existing 30 tools, host-side Python MCP server, paired encrypted guest protocol. |
| [NativeLab](native-lab.md) | Local tag `native-lab-baseline` at `b0a3b63` | Direct MCP over restricted loopback HTTP. Ping and a limited about response only. |
| [Native tool code](../native/kit/) | `4da7b63` on `codex/native-os9-mcp` | Parses `tools/list` and `tools/call`, validates arguments and streams JSON-RPC results using C. At this baseline all remote calls deny access. |
| [Offline harness](../native/bench/) | `11c4b9c` on the same branch | ToolBench supplies fixed JSON-RPC requests to the native code. ToolTarget is a separate synthetic UI test fixture. Neither executable links Open Transport. No Python interpreter or translation process runs in the guest. |

## What was exercised

Every row passed in the offline guest. Current native builds use the short names in the table. Earlier builds used the `classic_mac_` prefix. All HTTP calls other than ping and limited about were independently refused, including requests with the correct lab ticket.

| Tool or tools | Observation in the guest |
| --- | --- |
| `list_targets` | Reported `local: pong` from the one running server. There is no fleet on the guest. |
| `ping`, `heartbeat`, `get_about` | Returned pong, the expected foreground application, Mac OS 9.2.1 and 98,304 KiB. The separate HTTP about response omits foreground app, pointer and display. |
| `screenshot` | Captured a known 128 × 32 black and white swatch on the main screen at steps 1, 2 and 4. Verified PNG chunks, CRC, decompression, dimensions and every pixel. |
| `list_processes`, `list_windows`, `get_front_window` | Found the test processes and the fixture window. Its title confirmed events as they arrived. |
| `list_menus`, `get_menu_items`, `menu_select` | Read File, resolved Mark to Command-M and observed the fixture's menu acknowledgement. |
| `mouse_move`, `click`, `mouse_drag` | Verified global pointer position and both down and up coordinates. The native adapter waits for movement and checks the foreground process before button-down. No gesture retries. |
| `type_text`, `key_press` | ToolTarget received `Hello 9` in order and a Return key event. |
| `set_clipboard`, `get_clipboard` | Replaced the guest scrap with a synthetic accented line and read it back. The test only reads after the write succeeds. |
| `launch_app`, `activate_app`, `quit_app` | Launched ToolTarget by CD path, switched to ToolBench and back, then confirmed the target disappeared from the process list. |
| `send_appleevent`, `open_document` | The fixture observed the extra open-application event and a single document in the open-documents event. It does not read document contents. |
| `get_volumes`, `create_folder`, `list_folder` | Found the boot and test volumes. Created a new folder in the snapshot and checked file names, creator, type and both fork sizes. |
| `write_text`, `read_text` | Verified Mac Roman, CR/LF conversion, byte ranges, create-only refusal and resource-fork preservation on replacement. |
| `upload_file`, `download_file` | Transferred synthetic MacBinary with 33,001 data bytes and 157 resource bytes. Compared both forks and type/creator. Checked raw bytes, invalid CRC, wrong offset, resource loss refusal and cancellation before replacing an existing file. |

Earlier runs exposed an incorrect harness precondition, case-sensitive assumptions about the boot volume, excessive parser preallocation on a large base64 string and a pointer timing race. The final runs used the same app binaries with fresh test folders in one snapshot.

## How the boundaries work

The [router](../native/kit/schema.c) admits a request only during a valid run. The remote path requires both verified session security and independent local consent. Both return false in the offline app. Only the separate `KIT_HTTPS` build connects them to verified TLS state and local approval. No JSON property, bearer or app preference grants those privileges. The fixture entry point exists only in builds compiled with `KIT_OFFLINE`. It checks foreground approval at startup, rejects reentry and stops on quit. There is no listener, file inbox or Apple event accepting external tool requests. [The lab HTTP build](../native/CMakeLists.txt) excludes the private router entirely.

The [adapter](../native/kit/glue.c) reuses the paired guest's Toolbox operations in `guest/controls.c`, `guest/screen.c` and `guest/files.c`. Callbacks deliver data to in-process buffers and result writers. It never invokes the paired networking or key code. Mac Roman strings and US keyboard shortcuts are converted in C. Unsupported characters, unknown arguments, duplicates, invalid paths, unexpected targets and out-of-range numbers fail before dispatch. A tool operation may also return an MCP `isError` result.

[PNG output](../native/kit/png.c) consumes the existing RGB555 packets and writes image content incrementally. One RGB scanline, a 48 KiB zlib allocation pool, 4 KiB IDAT blocks and a small base64 buffer avoid an additional full-screen image. Capture yields every 16 output rows. A 32 KiB JSON arena handles a bounded 48 KiB in-place request. The sink must discard an incomplete result if a stream fails. ToolBench's 48 KiB result collector is only for small fixtures. Large image delivery over HTTPS is still untested.

### File contract without a host exchange folder

The [transfer implementation](../native/kit/transfer.c) expects a client to supply and collect bytes. `filename` is a label, never a host filesystem path. Optional `target` can be `local` or null. A client must select the server itself. `list_targets` accepts no arguments. The transfer contract differs from the paired version.

* For `upload_file` send `path`, `filename` and `data` containing standard base64. The decoded block limit is 32,768 bytes. For multiple blocks, repeat the same total encoded-file **byte** length, destination, label, mode, metadata and overwrite policy, using the previous `structuredContent.nextOffset` as `offset`. The length counts bytes before base64 expansion. The first block starts at zero. A new offset-zero upload discards the previous pending transfer. There is one pending transfer per app.
* For `download_file` send `path`, `filename` and optional `offset` and `length`. The default is 16,384 bytes. Decode `structuredContent.data` and continue at `nextOffset` until `eof`. The server reads just the requested section of a virtual MacBinary file, including padding. Keep the source unchanged across calls. There is no cross-request snapshot or resume token.
* MacBinary is the default. A validated header carries type, creator, fork sizes and selected Finder flags. Combined fork size is limited to 128 MiB. Raw mode (`macbinary=false`) refuses a download with resources. Multi-block upload requires temporary disk space for the incoming stream plus a staged destination. Single-block writes avoid the initial spool. Explicit overwrite is required. The underlying Toolbox code uses a sibling staging file and exchanges files on replacement.

A single raw test upload has this argument shape.

```json
{"path":"Untitled:Work:Demo","filename":"demo.raw","macbinary":false,"data":"AAEC/w=="}
```

## Reproduce on Vega

Use the sibling checkout. Prerequisites match the [native lab guide](native-lab.md#reproduce-the-test), with the existing verified yyjson archive, the local Retro68 source tree for zlib, and the independent read-only scratch disk. No dependency download is required. The disk must have an English OS 9.2.1 installation with a boot volume named Untitled. Use a fresh snapshot each session. Never attach a host share.

```sh
cd "$HOME/Developer/Repositories/classic-mcp-native"
export PATH="$HOME/.nvm/versions/node/v22.17.1/bin:$PATH"
tools/kit-test.sh
tools/bench-build.sh
tools/bench-qemu.sh
```

The launcher uses `-snapshot -nic none`, 96 MiB, a read-only HFS test CD and a private Unix QMP socket. In a second terminal in the same directory, use the commands below individually. Check `scratch/bench/check.png` privately after each screen command. Wait for startup and verify the highlighted item before opening it. To use the normal Finder UI instead, launch with `QEMU_DISPLAY=cocoa`.

```sh
export NATIVE_BENCH=1
node tools/native-qmp.mjs status screen
# Only if Disk First Aid shows Done
node tools/native-qmp.mjs return
# When Finder has finished restoring windows
node tools/native-qmp.mjs close-windows select-cd screen
# Confirm MCP Tools
node tools/native-qmp.mjs open select-bench screen
# Confirm ToolBench
node tools/native-qmp.mjs open screen
# Read the consent prompt, then run the fixed suite
node tools/native-qmp.mjs run-offline
# Once Finished appears
node tools/native-qmp.mjs screen
../classic-mcp/.venv/bin/python -IB tests/bench_report.py
node tools/native-qmp.mjs quit-app
```

The report reader checks the fixed 1024 × 768 status marks and prints only the expected names and pass count. The private screenshot stays in ignored scratch. To repeat, select ToolBench in the open CD window, reopen and approve again. When done, use Finder's **Shut Down**, or `node tools/native-qmp.mjs power-key` and confirm the guest prompt with `return`. Wait for QEMU to exit. Unset `NATIVE_BENCH` before using NativeLab.

### Results and checks

* ToolBench had a 302,568-byte data fork and 428-byte resource fork. The MacBinary file was 303,232 bytes. The test app requests 1,536 KiB preferred and 1,024 KiB minimum, including test-only input, result, pattern and decompression buffers. Production memory use and physical machine speed remain unmeasured.
* The host C tests ran with AddressSanitizer and UndefinedBehaviorSanitizer. Test-only Python verified MCP SDK shapes, JSON Schemas, the 30 paired names, MacBinary CRC and 16,384 pixels of a second multi-IDAT PNG. All 15 paired unit tests also passed with `../classic-mcp/.venv/bin/python -B -m unittest discover -s tests -v`.
* Boot the separate [HTTP lab](native-lab.md#reproduce-the-test) and choose **Start Demo**. Run `node tools/native-sdk.mjs`, `node tools/native-wire.mjs --kit` and `../classic-mcp/.venv/bin/python -IB tools/native-client.py`. Both SDKs returned only ping and limited about. All 98 HTTP checks passed. With a valid lab ticket the other 28 names returned JSON-RPC error `-32602` under both tested revisions. JSON claims of authorization did not grant access. The endpoint was closed before Start Demo and after Command-Q.
* The offline VM had no IP sockets. The HTTP VM had only `127.0.0.1:19861` forwarded under restricted QEMU user networking. Both shut down, leaving no listener, PID file or control socket. `qemu-img check scratch/os9.qcow2` passed and `cmp scratch/os9.qcow2 ../classic-mcp/scratch/os9.qcow2` matched. The original paired project and the two-tool HTTP app sources are unchanged.

## Remaining work

See [the HTTPS test results](native-https.md) for the subsequent transport, authorization and streaming work. Physical provisioning and signed-in desktop client integration remain open.
