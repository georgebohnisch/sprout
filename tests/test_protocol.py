import struct
import tempfile
import unittest
from pathlib import Path

from nacl.exceptions import CryptoError

from classic_mcp.display import key_args, unpack_screen
from classic_mcp.wire import (
    CHUNK,
    ERROR,
    MORE,
    OK,
    READY,
    Fleet,
    MacError,
    Target,
    command,
    decode,
    decrypt,
    encode,
    encrypt,
    number,
    path_bytes,
)


class FragmentedPeer:
    """Test the client without an open listener or a guest disk."""

    key = bytes(range(32))
    hello = b"CMC1" + bytes(range(12))

    def __init__(self, replies, *, corrupt=False):
        self.replies = replies
        self.corrupt = corrupt
        self.pending = bytearray(self.hello)
        self.received = []
        self.sequence = 0
        self.prefix = None

    def sendall(self, data):
        (size,) = struct.unpack_from(">I", data)
        if not self.sequence:
            self.prefix = data[4:24]
            data = data[:4] + data[24:]
        assert len(data) == 4 + size
        self.received.append(
            decrypt(data[4:], self.hello, self.prefix + number(self.sequence), self.key)
        )
        self.sequence += 1

    def settimeout(self, _):
        pass

    def recv(self, n):
        if not self.pending:
            if not self.replies:
                return b""
            payload = self.replies.pop(0)
            nonce = self.prefix + struct.pack(">I", self.sequence | 0x80000000)
            box = encrypt(payload, self.hello, nonce, self.key)
            if self.corrupt:
                box = box[:-1] + bytes([box[-1] ^ 1])
            self.pending.extend(number(len(box)) + box)
            self.sequence += 1
        end = min(n, 3)
        value = bytes(self.pending[:end])
        del self.pending[:end]
        return value


class WireTests(unittest.TestCase):
    def setUp(self):
        self.target = Target("test", "localhost", 1, FragmentedPeer.key)

    def test_partial_reads_and_multiple_replies(self):
        sock = FragmentedPeer([bytes([MORE]) + b"po", bytes([OK]) + b"ng"])
        self.assertEqual(self.target._exchange(sock, command("ping"), None, None), b"pong")
        self.assertEqual(sock.received, [b"ping\0"])

    def test_upload_waits_for_ready_and_shares_counter(self):
        sock = FragmentedPeer([bytes([READY]), bytes([OK])])
        self.target._exchange(sock, b"write\0", [b"one", b"two"], None)
        self.assertEqual(sock.received, [b"write\0", b"one", b"two"])

    def test_error_before_transfer_sends_no_body(self):
        sock = FragmentedPeer([bytes([ERROR]) + b"already exists"])
        with self.assertRaisesRegex(MacError, "already exists"):
            self.target._exchange(sock, b"write\0", [b"secret"], None)
        self.assertEqual(sock.received, [b"write\0"])

    def test_invalid_tag_rejected_before_sink(self):
        received = []
        sock = FragmentedPeer([b"\0bad"], corrupt=True)
        with self.assertRaises(CryptoError):
            self.target._exchange(sock, b"read\0", None, received.append)
        self.assertFalse(received)

    def test_bad_lengths_and_disconnect(self):
        for size in (0, 16, CHUNK + 18, 0xFFFFFFFF):
            sock = FragmentedPeer([])
            sock.pending.extend(struct.pack(">I", size))
            with self.assertRaises(MacError):
                self.target._exchange(sock, b"read\0", None, None)
        with self.assertRaisesRegex(MacError, "closed"):
            self.target._exchange(FragmentedPeer([]), b"read\0", None, None)

    def test_fleet_redacts_key_and_requires_target_when_ambiguous(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            (root / "host.key").write_bytes(b"a" * 32)
            path = root / "targets.json"
            path.write_text('{"targets":{"one":{"host":"127.0.0.1","key":"host.key"}}}')
            fleet = Fleet.load(path)
            self.assertNotIn("aaaaaa", repr(fleet))
            self.assertEqual(fleet.get(None).port, 19849)
            fleet.targets["two"] = self.target
            for invalid in (None, "other"):
                with self.assertRaises(MacError):
                    fleet.get(invalid)
            (root / "host.key").write_bytes(bytes(32))
            with self.assertRaises(ValueError):
                Fleet.load(path)

    def test_path_and_encoding(self):
        self.assertEqual(decode(encode("café\r\nX\nY")), "café\nX\nY")
        self.assertEqual(path_bytes("Mac HD:"), b"Mac HD:")
        for invalid in (
            ":x",
            "relative",
            "Mac::file",
            "Mac:bad\n",
            "Mac:" + "a" * 32,
            "Mac:Classic Key",
            "Mac:\U0001f34e",
        ):
            with self.assertRaises(MacError):
                path_bytes(invalid)
        with self.assertRaises(MacError):
            command("type", b"x" * CHUNK)

    def test_input(self):
        self.assertEqual(key_args("r", "cmd"), (number(0x0F72), number(256)))
        self.assertEqual(key_args("?", "ctrl"), (number(0x2C3F), number(4096 + 512)))
        self.assertEqual(key_args("return"), (number(0x240D), number(0)))
        with self.assertRaises(MacError):
            key_args("x", "unknown")

    def test_screen_packet(self):
        # Two red pixels, then green and blue.
        image = unpack_screen(bytes.fromhex("0004 0001 81 007c 01 e003 1f00"))
        self.assertEqual(image.size, (4, 1))
        self.assertEqual(
            [image.getpixel((i, 0)) for i in range(4)], [(255, 0, 0)] * 2 + [(0, 255, 0), (0, 0, 255)]
        )
        for data in ("", "0000 0000", "0001 0001 00", "0001 0001 81 007c", "ffff ffff"):
            with self.assertRaises(MacError):
                unpack_screen(bytes.fromhex(data))
