"""One authenticated command per TCP connection. Never retry a mutation."""

from __future__ import annotations

import json
import os
import socket
import struct
import threading
import time
from collections.abc import Callable, Iterable
from dataclasses import dataclass, field
from pathlib import Path

from nacl.bindings import crypto_aead_xchacha20poly1305_ietf_decrypt as decrypt
from nacl.bindings import crypto_aead_xchacha20poly1305_ietf_encrypt as encrypt
from nacl.exceptions import CryptoError

PORT = 19849
CHUNK = 32768
MAX_FILE = 128 * 1024 * 1024
MAX_REPLY = 12 * 1024 * 1024
OK, ERROR, MORE, READY = range(4)


class MacError(Exception):
    """Safe, client-facing error."""


def encode(text: str) -> bytes:
    try:
        return text.replace("\r\n", "\r").replace("\n", "\r").encode("mac_roman")
    except UnicodeEncodeError as exc:
        raise MacError(f"Not representable in Mac Roman at character {exc.start}") from None


def decode(data: bytes) -> str:
    return data.decode("mac_roman").replace("\r", "\n")


def path_bytes(path: str) -> bytes:
    data = encode(path)
    parts = data.removesuffix(b":").split(b":")
    if (
        b":" not in data
        or b"::" in data
        or any(c < 32 for c in data)
        or len(data) > 255
        or any(not 1 <= len(p) <= 31 for p in parts)
    ):
        raise MacError("Use a full HFS path like 'Macintosh HD:Work:Demo.c' (31 bytes per name)")
    if parts[-1].lower() == b"classic key":
        raise MacError("Pairing files are private. Use the local setup utility.")
    return data


def code(value: str) -> bytes:
    raw = encode(value)
    if len(raw) != 4:
        raise MacError("Expected a four-character Mac code")
    return raw


def number(value: int) -> bytes:
    if not 0 <= value <= 0x7FFFFFFF:
        raise MacError("Number outside supported range")
    return struct.pack(">I", value)


def command(op: str, *args: bytes) -> bytes:
    raw = op.encode("ascii") + b"\0"
    for arg in args:
        if len(arg) > CHUNK:
            raise MacError("Argument too long. Use upload_file for large files.")
        raw += struct.pack(">H", len(arg)) + arg
    if len(raw) > CHUNK:
        raise MacError("Command exceeds 32 KiB")
    return raw


def _receive(sock: socket.socket, length: int, deadline: float) -> bytes:
    result = bytearray()
    while len(result) < length:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise MacError("Mac response deadline exceeded. Check state before retrying.")
        sock.settimeout(min(20, remaining))
        part = sock.recv(length - len(result))
        if not part:
            raise MacError("Mac closed the connection. Check pairing and the Mac's status window.")
        result.extend(part)
    return bytes(result)


@dataclass
class Target:
    name: str
    host: str
    port: int
    key: bytes = field(repr=False)
    lock: threading.Lock = field(default_factory=threading.Lock, repr=False)

    def request(
        self,
        op: str,
        *args: bytes,
        upload: Iterable[bytes] | None = None,
        sink: Callable[[bytes], None] | None = None,
    ) -> bytes:
        request = command(op, *args)
        try:
            with self.lock, socket.create_connection((self.host, self.port), timeout=5) as sock:
                return self._exchange(sock, request, upload, sink)
        except CryptoError:
            raise MacError("Mac response failed authentication. Check the pairing.") from None
        except OSError as exc:
            raise MacError(
                f"{self.name} I/O failed ({exc.strerror or 'timeout'}). Check the Mac before retrying."
            ) from None

    def _exchange(self, sock, request, upload, sink):
        deadline = time.monotonic() + (600 if upload is not None or sink else 60)
        hello = _receive(sock, 16, deadline)
        if hello[:4] != b"CMC1":
            raise MacError("Wrong Classic MCP protocol or port")
        prefix = os.urandom(20)

        def send(seq, data):
            nonce = prefix + number(seq)
            packet = encrypt(data, hello, nonce, self.key)
            sock.sendall(number(len(packet)) + (prefix if seq == 0 else b"") + packet)

        send(0, request)
        seq, size = 1, 0
        result = bytearray()
        while True:
            (length,) = struct.unpack(">I", _receive(sock, 4, deadline))
            if not 17 <= length <= CHUNK + 17:
                raise MacError("Invalid frame length")
            packet = _receive(sock, length, deadline)
            nonce = prefix + struct.pack(">I", seq | 0x80000000)
            reply = decrypt(packet, hello, nonce, self.key)
            seq += 1
            status, payload = reply[0], reply[1:]
            if status == ERROR:
                raise MacError(decode(payload))
            if status == READY and upload is not None and seq == 2 and not payload:
                for chunk in upload:
                    if not 0 < len(chunk) <= CHUNK or time.monotonic() >= deadline:
                        raise MacError("Invalid upload block or upload timeout")
                    send(seq, chunk)
                    seq += 1
                upload = None
                continue
            if status not in (OK, MORE) or upload is not None or (status == MORE and not payload):
                raise MacError("Unexpected Classic MCP frame")
            size += len(payload)
            if size > (MAX_FILE + 32 if sink else MAX_REPLY):
                raise MacError("Mac response exceeds transfer limit")
            if sink:
                if payload:
                    sink(payload)
            else:
                result.extend(payload)
            if status == OK:
                return bytes(result)


@dataclass
class Fleet:
    targets: dict[str, Target]
    exchange: Path | None = None

    def get(self, name: str | None) -> Target:
        if name is None and len(self.targets) == 1:
            return next(iter(self.targets.values()))
        if name not in self.targets:
            raise MacError("Choose a target from classic_mac_list_targets")
        return self.targets[name]

    @classmethod
    def load(cls, path: Path) -> Fleet:
        config = json.loads(path.read_text())
        targets = {}
        for name, entry in config["targets"].items():
            if not name or not isinstance(entry["host"], str) or not entry["host"].strip():
                raise ValueError("Invalid target name or host")
            key = (path.parent / entry["key"]).read_bytes()
            port = entry.get("port", PORT)
            if len(key) != 32 or not any(key) or type(port) is not int or not 1 <= port <= 65535:
                raise ValueError(f"Invalid key length or port for {name}")
            targets[name] = Target(name, entry["host"], port, key)
        if not targets:
            raise ValueError("Configure at least one target")
        exchange = config.get("exchange")
        return cls(targets, (path.parent / exchange).resolve(strict=True) if exchange else None)
