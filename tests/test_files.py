import os
import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock

from classic_mcp.files import FileInfo, download, upload, write_text
from classic_mcp.wire import CHUNK, MacError


class FilesTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.target = Mock()
        self.file = "Disk:Test App"

    def test_app_round_trip(self):
        data, resource = os.urandom(CHUNK + 10), os.urandom(CHUNK + 1)
        header = struct.pack(">4s4sIII", b"APPL", b"DEMO", len(data), len(resource), 0x2000)

        def supply(*args, sink):
            for part in (header, data[:CHUNK], data[CHUNK:], resource[:CHUNK], resource[CHUNK:]):
                sink(part)

        self.target.request.side_effect = supply
        download(self.target, self.root, self.file, "app.bin", True)
        calls = []

        def consume(*args, upload):
            calls.append((args, list(upload)))

        self.target.request.side_effect = consume
        upload(self.target, self.root, "app.bin", self.file, True, "", "", False)
        args, blocks = calls[0]
        self.assertEqual(args[2:4], (b"APPL", b"DEMO"))
        self.assertEqual(args[6], bytes.fromhex("00002000"))
        self.assertEqual(blocks, [data[:CHUNK], data[CHUNK:], resource[:CHUNK], resource[CHUNK:]])

    def test_forkless_text_and_line_endings(self):
        write_text(self.target, "Disk:hello", "Hello\ncafé", "ttxt", False)
        args = self.target.request.call_args
        self.assertEqual(args.args[:4], ("write", b"Disk:hello", b"TEXT", b"ttxt"))
        self.assertEqual(list(args.kwargs["upload"]), [b"Hello\rcaf\x8e"])

    def test_incomplete_and_lossy_downloads_never_publish(self):
        self.target.request.side_effect = lambda *args, sink: sink(
            struct.pack(">4s4sIII", b"APPL", b"DEMO", 0, 80, 0)
        )
        for macbinary in (True, False):
            with self.assertRaises(MacError):
                download(self.target, self.root, self.file, "test", macbinary)
        self.assertEqual(list(self.root.iterdir()), [])

    def test_no_overwrite_or_symlink_escape(self):
        (self.root / "keep").write_text("original")
        (self.root / "link").symlink_to(self.root / "keep")
        for name in ("keep", "../etc", "/tmp/test", ".hidden", "link", "one/two"):
            with self.assertRaises(MacError):
                download(self.target, self.root, self.file, name, True)
        with self.assertRaises(MacError):
            upload(self.target, self.root, "link", self.file, False, "TEXT", "ttxt", False)
        self.assertEqual((self.root / "keep").read_text(), "original")
        self.target.request.assert_not_called()

    def test_macbinary_rejects_bad_crc_and_missing_resource_fork(self):
        header = bytearray(FileInfo(b"APPL", b"DEMO", 0, 1).header(b"App"))
        with self.assertRaises(MacError):
            FileInfo.from_macbinary(bytes(header), 128)
        header[65] ^= 1
        with self.assertRaises(MacError):
            FileInfo.from_macbinary(bytes(header), 256)
