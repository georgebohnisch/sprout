#!/usr/bin/env python3
"""Create one private host configuration and matching Mac setup disk."""

import argparse
import hashlib
import json
import os
import secrets
import shutil
import subprocess
import tempfile
from pathlib import Path


def image(directory: Path, application: Path, label: str = "CMSetup") -> None:
    disk = (directory / "setup.iso").resolve()
    with tempfile.TemporaryDirectory(dir=directory) as home:

        def run(*args):
            subprocess.run(args, env={**os.environ, "HOME": str(Path(home).resolve())}, check=True)

        with disk.open("xb") as stream:
            stream.truncate(2 * 1024 * 1024)
        run("hformat", "-l", label, disk)
        try:
            run("hmkdir", ":Classic MCP")
            run("hcopy", "-m", application, ":Classic MCP:ClassicMCP")
            run("hcopy", "-r", directory / "Classic Key", ":Classic MCP:Classic Key")
            # Alternative for Macs without an optical drive. Both files can
            # cross non-HFS media and be decoded with a MacBinary utility.
            portable = directory / "MacBinary"
            portable.mkdir()
            shutil.copyfile(application, portable / "ClassicMCP.bin")
            run("hcopy", "-m", ":Classic MCP:Classic Key", portable / "Classic Key.bin")
            run("hls", "-l", ":Classic MCP")
        finally:
            run("humount")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="New private folder, e.g. scratch/powerbook")
    parser.add_argument("host", help="IP address or hostname of the classic Mac")
    parser.add_argument("--port", default=19849, type=int, help="Use 19850 for the QEMU test VM")
    parser.add_argument("--name", default="mac")
    parser.add_argument("--app", type=Path, default=Path("scratch/build/ClassicMCP.bin"))
    args = parser.parse_args()
    if not args.app.is_file() or not all(
        shutil.which(c) for c in ("hformat", "hcopy", "hmkdir", "hls", "humount")
    ):
        parser.error("Build ClassicMCP.bin first and install hfsutils")
    if not 1 <= args.port <= 65535 or not args.name or not args.host:
        parser.error("Provide a valid target name, host and port")
    os.umask(0o077)
    root = args.directory
    root.mkdir(parents=True, exist_ok=False)
    # The 128-bit random code can be typed directly on an unpaired Mac.
    # Two checksum bytes catch typos before the Mac saves a key.
    seed = secrets.token_bytes(16)
    key = hashlib.blake2b(seed, digest_size=32).digest()
    digits = (seed + key[:2]).hex().upper()
    code = " ".join(digits[i : i + 6] for i in range(0, 36, 6))
    (root / "Pairing Code.txt").write_text(code + "\n")
    (root / "host.key").write_bytes(key)
    (root / "Classic Key").write_bytes(key + bytes(4))
    (root / "exchange").mkdir()
    config = {
        "targets": {args.name: {"host": args.host, "port": args.port, "key": "host.key"}},
        "exchange": "exchange",
    }
    (root / "targets.json").write_text(json.dumps(config, indent=2) + "\n")
    image(root, args.app)
    print(f"Private setup media: {root / 'setup.iso'}")
    print(f"Private MacBinary alternative: {root / 'MacBinary'}")
    print(f"Private pairing code for the standalone app: {root / 'Pairing Code.txt'}")
    print(f"MCP configuration: {root / 'targets.json'}")


if __name__ == "__main__":
    main()
