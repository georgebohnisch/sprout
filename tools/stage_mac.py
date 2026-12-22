#!/usr/bin/env python3
"""Stage a key-free, Finder-launchable copy on a macOS-mounted AFP volume."""

import argparse
import subprocess
from pathlib import Path

from classic_mcp.files import FileInfo

README = """Classic MCP for Mac OS 9 - PowerPC

1. Make a new folder on your Mac's own hard disk. Copy ClassicMCP
   into it using Finder. Use the application on the local disk.
   If the icon is a document, copy ClassicMCP.bin instead and
   decode it locally with StuffIt Expander (MacBinary).

2. Open ClassicMCP. On your modern computer, open the private
   Pairing Code.txt created by tools/pair.py. Type the six groups
   into the Classic MCP window. Spaces are optional. Click Pair.
   The code is visible while you type. Delete edits and Esc clears.

3. Choose Allow Control. Give the IP address shown in the window
   to the operator of your paired host. The port is TCP 19849.

4. To disconnect, bring ClassicMCP forward and click Stop & Quit.
   On future launches, you only need to choose Allow Control.

Use a trusted private LAN. A paired controller can see the screen,
run applications and change files. Keep the code and Classic Key
private. Leave Classic Key next to the app on the local disk.
Never copy that folder back to a shared drive.

If startup fails, check the TCP/IP control panel, free disk space
and write access to the local folder. Use only one copy at a time.
"""


def verify(path: Path, expected: bytes):
    if path.read_bytes() != expected:
        raise OSError(f"Verification failed for {path.name}")


def write(path: Path, data: bytes):
    with path.open("xb") as stream:
        stream.write(data)
    verify(path, data)


def metadata(path: Path, codes: bytes):
    name = "com.apple.FinderInfo"
    subprocess.run(["/usr/bin/xattr", "-wx", name, (codes + bytes(24)).hex(), path], check=True)
    actual = subprocess.check_output(["/usr/bin/xattr", "-px", name, path], text=True)
    if bytes.fromhex(actual)[:8] != codes:
        raise OSError(f"Finder type or creator did not survive for {path.name}")


def stage(destination: Path, binary: Path):
    raw = binary.read_bytes()
    info = FileInfo.from_macbinary(raw[:128], len(raw))
    if info.kind != b"APPL" or info.creator != b"CMCP" or not info.data or not info.resources:
        raise ValueError("Expected a ClassicMCP MacBinary application")
    offset = 128 + ((info.data + 127) // 128) * 128
    data = raw[128 : 128 + info.data]
    resources = raw[offset : offset + info.resources]
    destination.mkdir(exist_ok=False)
    write(destination / "ClassicMCP.bin", raw)
    notices = (Path(__file__).resolve().parents[1] / "docs" / "credits.md").read_text()
    for name, text in (("Read Me", README), ("Notices", notices)):
        path = destination / name
        write(path, text.replace("\n", "\r").encode("mac_roman"))
        metadata(path, b"TEXTttxt")
    app = destination / "ClassicMCP"
    write(app, data)
    resource = app / "..namedfork" / "rsrc"
    with resource.open("wb") as stream:
        stream.write(resources)
    metadata(app, info.kind + info.creator)
    verify(app, data)
    verify(resource, resources)
    print(f"Verified APPL/CMCP ({info.data} data, {info.resources} resource), MacBinary and notes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, help="New folder on a Mac-compatible volume")
    parser.add_argument("--app", type=Path, default=Path("scratch/build/ClassicMCP.bin"))
    args = parser.parse_args()
    stage(args.destination, args.app)
