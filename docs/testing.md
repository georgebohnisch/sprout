# Historical paired prototype tests

These results cover the paired prototype at `ee8f4a2`. See the [current QEMU instructions](classic-mcp.md#reproduce-the-qemu-test) and [release verification](classic-mcp.md#verification) for the standalone app.

## Physical Mac

Mac OS 9.2.1, 512 MiB physical RAM, 800 × 600 at 256 colors. The first hardware build was copied via AFP with both forks and Finder metadata intact. The agent reported 668 KiB of free heap during these tests. This machine ran the first build, before the startup error messages were revised.

* Both generated client entries launched the MCP server through the Python MCP SDK. The connection to the Mac was direct TCP. The operator allowed control locally.
* The server listed 30 tools. The Mac answered ping and reported memory, volumes, processes, the front window, menus and shortcuts. The controller received a full PNG and region captures.
* The controller created an 80-byte REALbasic source example on the desktop, verified the text, opened it in the running SimpleText application and downloaded a MacBinary copy. Source bytes and `TEXT/ttxt` matched. Select All changed the captured pixels. A click cleared the selection. After restoring the pointer the captured crop was identical to the original.
* The controller activated Aura, opened a new window, focused the address field, typed the address and pressed Return. A screenshot showed FrogFind rendered at `https://frogfind.com/` with the original window preserved.

These are selected hardware tests. The full tool suite, resource-fork round trip on an executable and REALbasic development run were tested in QEMU. The test client did not exercise signed-in Claude or ChatGPT conversations. No private hardware screenshots, keys or LAN configuration are distributed.

## Run the host tests

These historical tests target the paired version. Run `git show codex/archive-paired-python:README.md` for its original build and pairing instructions. For current guest tests see the [standalone server guide](classic-mcp.md#reproduce-the-qemu-test).

```sh
.venv/bin/python -m unittest discover -s tests -v
```

The tests use fragmented transport reads, an invalid authentication tag, early rejections, truncation, malformed image data, a MacBinary resource-fork round trip, host filename restrictions and actual MCP stdio discovery from both generated configurations. No guest is required.

## Reproduce the QEMU tests

Use a stopped, bootable PowerPC Mac OS 9 disk with TCP/IP over Ethernet and SimpleText installed. On macOS, make an independent copy in a **new** scratch area. On APFS, `cp -c` makes a copy-on-write clone. Check for backing files first. If there is a chain, flatten it with `qemu-img convert -O qcow2` into a new file under scratch. Never point QEMU at your working image.

```sh
brew install qemu
mkdir -p scratch
test ! -e scratch/os9.qcow2 && cp -c /path/to/standalone.qcow2 scratch/os9.qcow2
qemu-img check scratch/os9.qcow2
.venv/bin/python tools/pair.py scratch/trial 127.0.0.1 --port 19850 --name test
QEMU_DISPLAY=cocoa tools/qemu.sh trial/setup.iso
```

The launcher changes to `scratch/`, uses a temporary snapshot, restricts the user network, and binds only `127.0.0.1:19850` for forwarding to guest TCP 19849. The optional CD path is relative to scratch. The default display is headless. For another clone, set `QEMU_DISK` to a standalone qcow2 filename inside scratch. The default RAM allocation is 96 MiB. Set `QEMU_RAM_MB=512` for a larger guest. All guest writes disappear when the QEMU process exits.

1. Boot the guest and allow any disk check to finish. Open `CMSetup` and drag the entire `Classic MCP` folder to the guest hard disk. Eject the CD. Alternatively copy only the application to a new local folder and type the trial pairing code to test first-run setup.
2. Open the local application and click **Allow Control**. Leave SimpleText closed. From a second terminal in the repository, run the following.

```sh
.venv/bin/python tools/probe.py scratch/trial/targets.json
.venv/bin/python tools/test_qemu.py scratch/trial/targets.json --volume Untitled
```

The second test drives the UI, changes the clipboard, writes test files and leaves an unsaved SimpleText document in the disposable guest. It checks for the loopback test address and expects the English `Applications (Mac OS 9):SimpleText` layout. Supply the actual startup volume name. Use a fresh pairing folder for each new snapshot.

## Observations

* QEMU 11.1.3, mac99 with PMU, sungem, 1024 × 768. A 64 MiB configuration stopped in OpenBIOS before loading the system. This is not a measured minimum RAM requirement for ClassicMCP.
* Mac OS 9.2.1 passed the 30-tool suite at 96 MiB with virtual memory off, including on the updated build. The first boot at 96 MiB still had virtual memory enabled. The physical and logical memory readouts both reported 98,304 KiB after disabling it and cold booting a separate scratch copy.
* The 512 MiB guest was used to exercise REALbasic. In `Window1.Open`, the controller entered `Me.Title = "Classic MCP"` and `MsgBox "Hello from Mac OS 9!"`, ran the project, dragged the dialog and captured the result.
* Separate checks compared 8-, 16- and 32-bit modes against QEMU captures. Pixel differences on the sampled screens were within eight levels per channel after RGB555 conversion. The VM monitor was used for setup, local actions and independent verification. The MCP server has no VM monitor dependency.
* Invalid pairing material was rejected. No connection was available before local approval or after Stop & Quit. After interrupting a staged overwrite at 32 KiB, the old file was intact and no staging file was left behind.
* A 1 MiB random data upload and download matched byte-for-byte on the 96 MiB guest. The app reported 668 KiB of free heap both before and after. The guest requests a 768 KiB preferred and 512 KiB minimum SIZE resource. Actual process partition size varies with system configuration.

### Screenshot cost

One 32-bit 1024 × 768 screen contains 3,145,728 raw bytes. On the same static SimpleText desktop in the 96 MiB test, the following counts include the compact image header and runs, before transport framing or host PNG conversion.

| Capture | Image payload |
| --- | ---: |
| Full screen | 158,113 bytes |
| Every second pixel and row | 50,059 bytes |
| Every fourth pixel and row | 15,271 bytes |
| 370 × 125 crop at full scale | 2,319 bytes |

These figures depend on the displayed contents. Photographs and dithered wallpaper compress less efficiently than white documents. Use a preview to locate controls, then capture only the region of interest. No full-resolution second framebuffer is allocated on the Mac.
