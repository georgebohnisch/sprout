"""Stream both HFS forks through a private, explicitly configured drop folder."""

import binascii
import os
import stat
import struct
import tempfile
from contextlib import contextmanager
from dataclasses import dataclass
from pathlib import Path

from .wire import CHUNK, MAX_FILE, MacError, Target, code, encode, number, path_bytes


def _padding(size):
    return -size % 128


@dataclass(frozen=True)
class FileInfo:
    kind: bytes
    creator: bytes
    data: int
    resources: int = 0
    flags: int = 0

    def __post_init__(self):
        if self.data + self.resources > MAX_FILE:
            raise MacError("Transfer exceeds 128 MiB")

    @classmethod
    def from_macbinary(cls, header: bytes, size: int):
        if (
            len(header) != 128
            or header[0]
            or not 1 <= header[1] <= 63
            or header[74]
            or header[82]
            or header[120:122] != bytes(2)
            or binascii.crc_hqx(header[:124], 0) != int.from_bytes(header[124:126], "big")
        ):
            raise MacError("Expected a MacBinary file with a valid CRC and no secondary header")
        data, resources = struct.unpack_from(">II", header, 83)
        if size < 128 + data + (_padding(data) + resources if resources else 0):
            raise MacError("Incomplete MacBinary forks")
        return cls(header[65:69], header[69:73], data, resources, header[73] << 8 | header[101])

    def header(self, name: bytes) -> bytes:
        if not 1 <= len(name) <= 31:
            raise MacError("Expected a Mac filename")
        buf = bytearray(128)
        buf[1] = len(name)
        buf[2 : 2 + len(name)] = name
        buf[65:73] = self.kind + self.creator
        buf[73], buf[101] = (self.flags >> 8) & 255, self.flags & 255
        struct.pack_into(">II", buf, 83, self.data, self.resources)
        buf[122:124] = bytes([129, 129])
        struct.pack_into(">H", buf, 124, binascii.crc_hqx(buf[:124], 0))
        return bytes(buf)


def _local(root: Path | None, name: str):
    if not root:
        raise MacError("Configure an exchange directory to transfer local files")
    if (
        not name
        or name.startswith(".")
        or "/" in name
        or "\\" in name
        or ":" in name
        or any(ord(c) < 32 for c in name)
    ):
        raise MacError("Use one non-hidden filename inside the exchange directory")
    return root / name


@contextmanager
def _source(root: Path | None, filename: str):
    path = _local(root, filename)
    try:
        fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
        with os.fdopen(fd, "rb") as stream:
            meta = os.fstat(stream.fileno())
            if not stat.S_ISREG(meta.st_mode) or meta.st_nlink != 1:
                raise MacError("Only regular files with one link in exchange are supported")
            yield stream, meta.st_size
    except OSError as exc:
        raise MacError(f"Cannot read exchange file ({exc.strerror})") from None


def _upload(target, operation, path, info, overwrite, chunks):
    if path.endswith(":"):
        raise MacError("Supply a full destination filename")
    target.request(
        operation,
        path_bytes(path),
        info.kind,
        info.creator,
        number(info.data),
        number(info.resources),
        number(info.flags),
        number(int(overwrite)),
        upload=chunks,
    )
    return f"Saved {path} ({info.data} data bytes, {info.resources} resource bytes sent)"


def write_text(target: Target, path: str, text: str, creator: str, overwrite: bool):
    data = encode(text)
    chunks = (data[i : i + CHUNK] for i in range(0, len(data), CHUNK))
    return _upload(
        target, "write", path, FileInfo(b"TEXT", code(creator), len(data)), overwrite, chunks
    )


def upload(
    target: Target,
    root: Path | None,
    filename: str,
    path: str,
    macbinary: bool,
    kind: str,
    creator: str,
    overwrite: bool,
):
    with _source(root, filename) as (stream, size):
        info = (
            FileInfo.from_macbinary(stream.read(128), size)
            if macbinary
            else FileInfo(code(kind), code(creator), size)
        )

        def blocks():
            for length in (info.data, info.resources):
                remaining = length
                while remaining:
                    part = stream.read(min(CHUNK, remaining))
                    if not part:
                        raise MacError("Exchange file changed during upload")
                    yield part
                    remaining -= len(part)
                if macbinary:
                    stream.seek(_padding(length), os.SEEK_CUR)

        return _upload(target, "upload", path, info, overwrite, blocks())


def download(target: Target, root: Path | None, path: str, filename: str, macbinary: bool):
    """Publish atomically, never following or replacing a pre-existing host file."""
    end = _local(root, filename)
    if end.exists() or end.is_symlink():
        raise MacError("Exchange file already exists. Choose a new filename.")
    name = path_bytes(path).split(b":")[-1]
    info = None
    received = 0
    try:
        with tempfile.NamedTemporaryFile(dir=root) as tmp:

            def accept(part):
                nonlocal info, received
                if info is None:
                    if len(part) != 20:
                        raise MacError("Missing fork information")
                    info = FileInfo(*struct.unpack(">4s4sIII", part))
                    if macbinary:
                        tmp.write(info.header(name))
                    elif info.resources:
                        raise MacError("Resource fork present. Download as MacBinary.")
                    return
                if received < info.data < received + len(part):
                    raise MacError("Unexpected fork boundary")
                tmp.write(part)
                received += len(part)
                if macbinary and received == info.data:
                    tmp.write(bytes(_padding(info.data)))

            target.request("download", path_bytes(path), sink=accept)
            if not info or received != info.data + info.resources:
                raise MacError("Incomplete download")
            if macbinary:
                tmp.write(bytes(_padding(info.resources)))
            tmp.flush()
            os.link(tmp.name, end)
    except OSError as exc:
        raise MacError(f"Cannot save exchange file ({exc.strerror})") from None
    return f"Downloaded {filename} ({info.data} data bytes, {info.resources} resource bytes)"
