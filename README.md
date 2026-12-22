# Classic MCP on Mac OS 9

**Classic MCP for Mac OS 9** · [Setup, screenshots, client trust and verification](docs/classic-mcp.md)

This single PowerPC app serves 38 native MCP tools. A new installation opens with **Server Stopped**, HTTP and **no authentication**. **Start Server** takes effect immediately. Use it only on a trusted, isolated private LAN. **Anyone on the permitted network can control the Mac while it is running.** HTTP exposes traffic and any token. **Stop Server** disconnects clients and leaves the app open.

Use **Edit → Preferences…** (Command-comma) to select HTTPS, require a bearer token, export the public CA or opt into launching the app at startup. For private work, use both HTTPS and a token. There is no Python bridge, host helper or client certificate requirement. The [Request Log](docs/classic-mcp.md#server-status-and-request-log) automatically saves accepted JSON requests, client IP addresses, method or tool names and results on local disk until you clear it. **Request bodies are stored unencrypted** and may include private files and text.

**Classic MCP 0.4.2** adds [copyable error details](docs/classic-mcp.md#inspect-a-failure). For an upgrade, turn off **Launch at startup** in the previous app first and follow the [upgrade steps](docs/classic-mcp.md#upgrading-to-042). Existing client URLs, tokens, trust and log records carry over.

The server advertises 38 short tool names. Refresh the client's tool list and use `ping`, `screenshot` or `get_system_info` directly. The old `classic_mac_` names are no longer accepted by native builds. Client-specific namespaces still apply.

The [previous mutual TLS build and earlier physical iMac results](docs/legacy-mtls-history.md#physical-imac-december-22-2026) are preserved at `9b98bb4`. Its enrollment and unlock code don't apply to this version.

### Working on the native app

Look for avoidable errors while testing the real workflow. Reproduce a reported failure in an isolated guest and record what the client received and what the Mac actually did. Prefer a small fix with an observable result. Cover consecutive calls, already-completed actions and failure recovery without masking a race with client delays. Document a workaround when the OS imposes a limit. Keep the Mac’s memory and cooperative event loop in mind.

**Native HTTPS in QEMU** · [Build, test and security boundaries](docs/native-https.md)

`SecureMac` runs 38 MCP tools in one PowerPC app, including TLS 1.3, HTTP, JSON-RPC, PNG and MacBinary. It requires a pinned client certificate and **Allow Control** in the guest. The HTTPS build uses disposable credentials and a restricted QEMU network. It has no Python server or translation process. Keep this disposable build in QEMU.

The [eight additional tools](docs/native-extensions.md) wait for windows and dialogs, inspect standard controls, search a specified folder, copy, move or rename files, and report system information. They are available in Classic MCP and the separate SecureMac HTTPS build.

**Offline tool port** · [Tool-by-tool results and transfer contract](docs/native-tools.md)

`ToolBench` runs a fixed network-free suite after local consent. `ToolTarget` receives synthetic input.

**Two-tool HTTP experiment on `codex/native-os9-mcp`** · [Build, test results and next steps](docs/native-lab.md)

`NativeLab` runs an MCP Streamable HTTP server in one PowerPC application. A client talks straight to the guest. Open the `MCP Trial` disc in the isolated QEMU snapshot, run `NativeLab` and choose **Start Demo**. The two tools return a ping and live OS version, RAM and clock ticks. Python is optional for verifying compatibility with a second client.

Keep this build inside the test VM. It uses plaintext loopback HTTP with a disposable test ticket embedded in the app. Keep the image and all of `scratch/` private. The steps below are for the existing paired application only.

---

## Paired ClassicMCP prototype

Control a PowerPC Mac running Mac OS 9 from Claude or ChatGPT on a modern computer. The desktop client starts a local Python MCP server over stdio. A small, visible Mac application listens over Open Transport after you allow control.

The two machines communicate directly over TCP. You can eject the installation disk or disconnect AFP once the application is on the Mac. QEMU is only used for development.

**Preview 0.1.0.** All 30 tools passed on Mac OS 9.2.1 in QEMU, including a run with 96 MiB of RAM and virtual memory off. A physical Mac running 9.2.1 also passed file, screen and input tests with SimpleText and Aura. The hardware checks used real MCP sessions started from the generated client settings. Interactive desktop client sessions remain unverified.

See the [paired prototype tests and resource measurements](docs/testing.md) for the REALbasic development run.

## Install on a Mac

If you already have the private host folder and a copy of ClassicMCP, start at step 1. For a new installation, follow [Build and pair](#build-and-pair) first.

1. **Copy the application** into a new writable folder on the Mac’s local hard disk. On an AFP share, drag `ClassicMCP` in Finder. If you only have `ClassicMCP.bin`, decode it as MacBinary on the Mac with StuffIt Expander. Both file forks matter.
2. **Pair locally.** Open the app. Read `Pairing Code.txt` on the modern computer and type its six groups into the Mac window. Spaces are optional. Click **Pair**. The app checks for typos and creates `Classic Key` beside itself. The code is visible as you type.
3. **Choose Allow Control.** The window shows the Mac’s IP address and TCP port 19849. Set `host` in your private `targets.json` to this IP. If the IP is missing, check the TCP/IP control panel. Leave the app running.
4. **Test the connection** from the modern computer. This checks the connection, system, disks and a reduced image. Supply `--png scratch/first-screen.png` to save a full screenshot to a new file.

```sh
.venv/bin/python tools/probe.py scratch/hardware/targets.json
```

5. **Connect one desktop client** using [the instructions below](#connect-a-client). To end the session, bring ClassicMCP forward and click **Stop & Quit**. Pairing persists. Subsequent launches still require **Allow Control**.

### Keep the pairing private

Use a trusted, isolated LAN. Keep TCP 19849 off the internet. Anyone with the pairing code or key can control the Mac while sharing is enabled. A paired operator can see the screen and clipboard, change files and run programs. Screenshots, files and tool results can enter the model conversation. Close private documents before allowing control.

Keep `Pairing Code.txt`, `host.key`, `Classic Key`, the paired MacBinary folder and `setup.iso` private. Never copy the paired application folder back to a share. Use a fresh pairing per Mac and after restoring an old disk or VM snapshot. To revoke a pairing, quit the application and remove the old `Classic Key` locally before pairing with a fresh host configuration. [Technical details](docs/design.md) cover the protocol and its limits.

## Connect a client

Generated entries use absolute paths to the installed Python interpreter and configuration. Keep those paths stable. Regenerate entries in a new folder if you move the project. No credentials are embedded in the entries.

### Claude Desktop

Merge the `classic-mac` entry from `scratch/hardware/clients/claude.json` into the existing `mcpServers` object in `~/Library/Application Support/Claude/claude_desktop_config.json` on macOS. Keep other servers intact. Restart Claude Desktop and check the tool list. See [Connect local MCP servers](https://modelcontextprotocol.io/docs/develop/connect-local-servers).

For [Claude Code](https://code.claude.com/docs/en/mcp), run this from the project root.

```sh
claude mcp add --transport stdio classic-mac -- "$PWD/.venv/bin/python" -I -m classic_mcp --config "$PWD/scratch/hardware/targets.json"
```

### ChatGPT desktop and Codex

Use [OpenAI’s local plugin workflow](https://developers.openai.com/plugins/build/plugins#install-a-local-plugin-manually) on the computer that can reach your Mac.

```sh
codex plugin marketplace add "$PWD/scratch/hardware/clients/chatgpt"
```

Restart ChatGPT desktop. Open the Plugins Directory, select `classic-local` and install `classic-mac`. Use it in a [locally running thread](https://developers.openai.com/plugins/deploy/desktop-only). For a CLI install, use `codex plugin add classic-mac@classic-local`.

For a workspace using [ChatGPT on the web](https://help.openai.com/en/articles/12584461-connecting-custom-mcp-servers-in-chatgpt), check whether your workspace supports an [OpenAI Secure MCP Tunnel](https://developers.openai.com/api/docs/guides/secure-mcp-tunnels). Its local stdio command can use the same interpreter and arguments as `claude.json`. The Mac’s TCP port speaks a private protocol. Keep it behind your firewall. Cloud setup is separate and untested.

### First task

> Check the Mac’s memory and front application, list volumes and show a half-resolution screenshot. Wait for me before changing anything.

For a development task, try the following on a test volume.

> Make a new folder named MCP Demo on the startup disk. Create Hello.c containing a hello-world example. Read the file back, open it in SimpleText and show me just the document window.

Use [the tool guide](docs/design.md) for REALbasic, application installs and retrieving files. Use one controller at a time.

## Build and pair

Run from the project root on a modern Mac with Python 3.11 or newer. A checkout with `scratch/build/ClassicMCP.bin` already present can skip building the guest.

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -e .
brew install hfsutils
```

For a source build, install the command line developer tools and the [Retro68 prerequisites](https://github.com/autc04/Retro68). The toolchain build takes several gigabytes of disk space under `scratch/`. Skip `tools/toolchain.sh` if you have a working Retro68 installation and set `RETRO68` to its absolute prefix.

```sh
brew install boost cmake ninja gmp mpfr libmpc bison texinfo
tools/toolchain.sh
tools/build.sh
```

Create one **new private folder** per target. The example uses a placeholder until you know the IP. If already paired, keep the existing files and edit only `host`.

```sh
.venv/bin/python tools/pair.py scratch/hardware replace-with-ip.invalid --name power-mac
.venv/bin/classic-mcp --config scratch/hardware/targets.json --clients scratch/hardware/clients
```

The utility also makes private alternatives for one-time installation. The HFS volume in `setup.iso` contains a pre-paired `Classic MCP` folder to copy to a writable hard disk. Alternatively, decode both files from `MacBinary/` into a private local folder. Both methods skip typing the code. Use one method on one machine.

To distribute a **key-free** application on an AFP volume from macOS, give this utility a new destination folder. It writes a native application and MacBinary fallback and verifies Finder metadata and both forks.

```sh
.venv/bin/python tools/stage_mac.py /Volumes/Shared/classic-mcp
```

For development, see the [isolated QEMU walkthrough](docs/testing.md). See [credits and notices](docs/credits.md) for dependencies and references.
