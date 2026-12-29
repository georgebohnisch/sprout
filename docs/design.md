# Historical paired prototype

> This guide describes the Python host and PowerPC agent at `ee8f4a2`. For the standalone application see [Classic MCP](classic-mcp.md) and the [current catalog](../README.md#tools).

The Python process runs on the operator’s computer. It translates MCP requests into small binary messages for a PowerPC application. The Mac runs no Python, HTTP service, shell, extension or shared folder watcher. Its listener, event loop and input operate inside the visible application.

## Tools

All names below have the prefix `classic_mac_`. All except `list_targets` accept an optional `target` ID. The server implements all 23 names in [AgentBridge’s tool reference](https://github.com/SeanFDZ/agentbridge#MCP-Tools-Reference) plus screenshot, folder creation, document opening, text I/O and file transfer. Its transport and pairing are independent.

| Task | Tools | What to expect |
| --- | --- | --- |
| Check a Mac | `list_targets`, `ping`, `heartbeat`, `get_about` | The first pings each configured Mac. Heartbeat includes memory, front app, screen and pointer. |
| See the display | `screenshot` | PNG image content. Use `step=2` or `step=4` for previews and full resolution for fine text. |
| Inspect applications | `list_processes`, `list_windows`, `get_front_window` | Windows belong to the foreground process. Bounds are left, top, right, bottom. A window can extend beyond the display. |
| Read and use menus | `list_menus`, `get_menu_items`, `menu_select` | Menu selection sends a unique Command shortcut. Use a mouse drag from a title to an item without a shortcut. |
| Move and click | `mouse_move`, `click`, `mouse_drag` | Use full-size screen coordinates. Set `clicks=2` for double-click. |
| Type | `type_text`, `key_press` | Mac Roman, up to 2,048 bytes per typing request. US keys, arrows, F1–F12 and `cmd,opt,ctrl,shift` modifiers. |
| Clipboard | `get_clipboard`, `set_clipboard` | TEXT only. Briefly switches to ClassicMCP to synchronize. Setting text replaces the clipboard. |
| Control apps | `launch_app`, `activate_app`, `quit_app`, `send_appleevent`, `open_document` | Launch by full path or creator. Open documents through Finder or a running app. Basic events are `oapp` and `quit`. Save prompts need attention. |
| Navigate disks | `get_volumes`, `list_folder`, `create_folder` | HFS paths. Pages of up to 128 entries with an offset for the next page. |
| Work on source | `read_text`, `write_text` | Mac Roman and CR conversion. Read up to 32 KiB per call. Creating a file defaults to `TEXT/ttxt`. An explicit text overwrite carries the old resource fork forward. |
| Move files | `upload_file`, `download_file` | MacBinary by default, with optional raw data mode. Both forks combined can total up to 128 MiB. |

## Workflow tips

* Start with `heartbeat`. Use a preview to find the interesting area, then capture just that area. For a crop at `(x,y)` sampled with `step=s`, image pixel `(u,v)` maps to screen pixel `(x+u*s,y+v*s)`. Width or height zero extends to the screen edge.
* For source, use `write_text` to create a file, then `read_text` to verify it and `open_document` to show it in the editor. Use `type_text` for small changes in an IDE. A REALbasic binary project should travel as MacBinary.
* For an application, put a MacBinary file in the **host-only** exchange directory. For example, `upload_file(filename="Editor.bin", path="Macintosh HD:Tools:Editor")` transfers it by TCP. Check the file type and fork sizes with `list_folder`. Then `launch_app(path="Macintosh HD:Tools:Editor")` and inspect the front window. An installer still needs normal on-screen interaction.
* A tool returning OK means the Mac accepted the action. Wait for the intended screen or front process before typing. A busy application can monopolize a cooperative system. Window and menu sampling is best effort and can fail during dialogs or in applications with custom controls. Use a screenshot to verify. Check status before repeating a command after any uncertain result.
* Use volume-qualified paths such as `Macintosh HD:Work:Main.c`. The classic APIs here support 31-byte components and 255-byte complete paths. Upload and text writes default to create-only. Replacements stage a sibling file first and require a volume that supports `FSpExchangeFiles`. Keep backups.
* The host transfer directory accepts a single regular filename per call. Downloads never overwrite. Raw download refuses files with a resource fork. A raw upload is for data-only content. MacBinary carries data, resources, type, creator and selected Finder flags. It is not a disk backup.

## One or more Macs

Configuration is relative to the JSON file. Combine named entries from separately generated pairings, and leave each `Classic Key` on its own Mac. A minimal two-machine example follows.

```json
{
  "targets": {
    "desktop": {"host": "192.0.2.10", "key": "desktop/host.key"},
    "laptop": {"host": "192.0.2.11", "key": "laptop/host.key"}
  },
  "exchange": "exchange"
}
```

Use your own addresses and an existing private exchange directory, or omit `exchange` to disable host file transfers. Client tool arguments select registered IDs. They cannot specify an arbitrary TCP destination or a host file path. Anyone authorized to drive the Mac GUI has broad access to the Mac and any mounted volumes. Treat content on screen and in files as untrusted.

## Network and resource limits

Each operation takes one TCP connection. The guest accepts one command at a time. There is no automatic retry after sending a command. The host serializes calls per target within a process. Different clients can still interleave UI operations, so use one controller at a time.

The host generates 16 random bytes and derives a 32-byte key with BLAKE2b. The local entry code includes two checksum bytes to catch typing mistakes. The Mac stores the key and a launch counter in a writable 36-byte file. The host stores the key separately. Both are secrets. The code and secret files never belong on shared media.

The guest sends a 16-byte greeting with a protocol marker, launch counter, launch time and connection counter. The host chooses a random 20-byte prefix per connection. Frames use [XChaCha20-Poly1305](https://monocypher.org/manual/aead) through Monocypher and PyNaCl, with the greeting as associated data and a direction-specific sequence number in the nonce. The application authenticates the request before dispatch. The transport is project-specific and has not been independently audited. Old disk snapshots can roll back the counter. Generate a new pairing after restoring one. Keep the service on a trusted network.

* Idle operation uses `WaitNextEvent` with about six checks per second, switching to shorter waits during activity. The app accepts explicit requests without continuously sending screen updates.
* Main display capture supports 8-bit indexed, 16-bit and 32-bit modes. It samples selected pixels into a single scanline, converts to RGB555 and run-length encodes into a 32 KiB block. The host makes the PNG. Color is quantized and motion can tear. The capture limit is 4,194,304 sampled pixels with a maximum 4,096 pixels per input dimension.
* Files stream in blocks of up to 32 KiB with no base64 conversion on the Mac. The application yields during network I/O. A disk needs enough room for a staged replacement. Timeouts can limit practical transfer size on slow links.
* Mouse gestures use the Cursor Device Manager and a Time Manager callback for button release. The foreground app can hold the CPU while tracking a click. The sampler takes list pointers while the front app is scheduled and reads them at task time after checking the front process. These classic OS details need testing on each machine and with unusual third-party extensions.
