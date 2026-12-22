"""Classic display and keyboard formats. The agent only needs Mac Roman bytes."""

import io
import struct

from PIL import Image

from .wire import MacError, number


def unpack_screen(data: bytes) -> Image.Image:
    if len(data) < 4:
        raise MacError("Incomplete screen header")
    width, height = struct.unpack_from(">HH", data)
    if not (1 <= width <= 4096 and 1 <= height <= 4096 and width * height <= 4194304):
        raise MacError("Invalid capture dimensions")
    limit = width * height * 2
    pixels = bytearray()
    offset = 4
    while offset < len(data):
        tag = data[offset]
        offset += 1
        count = (tag & 127) + 1
        length = 2 if tag & 128 else 2 * count
        if offset + length > len(data) or len(pixels) + 2 * count > limit:
            raise MacError("Invalid pixel run")
        pixels.extend(data[offset : offset + length] * (count if tag & 128 else 1))
        offset += length
    if len(pixels) != limit:
        raise MacError("Truncated screenshot")
    return Image.frombytes("RGB", (width, height), bytes(pixels), "raw", "BGR;15")


def png(data: bytes) -> bytes:
    output = io.BytesIO()
    unpack_screen(data).save(output, "PNG", compress_level=3)
    return output.getvalue()


# US ADB virtual key positions, with matching EventRecord character codes.
_KEYS = {
    "return": (36, 13),
    "tab": (48, 9),
    "space": (49, 32),
    "delete": (51, 8),
    "escape": (53, 27),
    "enter": (76, 3),
    "home": (115, 1),
    "end": (119, 4),
    "pageup": (116, 11),
    "pagedown": (121, 12),
    "forwarddelete": (117, 127),
    "left": (123, 28),
    "right": (124, 29),
    "down": (125, 31),
    "up": (126, 30),
    **{
        f"f{i}": (k, 16)
        for i, k in enumerate([122, 120, 99, 118, 96, 97, 98, 100, 101, 109, 103, 111], 1)
    },
}
_CODES = {
    c: i
    for i, c in enumerate("asdfhgzxcv\0bqweryt123465=97-80]ou[ip\0lj'k;\\,/nm.\0\0" + chr(96))
    if c != "\0"
}
_SHIFTED = dict(zip('!@#$%^&*()_+{}|:"<>?~', "1234567890-=[]\\;',./" + chr(96)))
_MODIFIERS = {"cmd": 256, "shift": 512, "opt": 2048, "ctrl": 4096}


def key_args(key: str, modifiers: str = "") -> tuple[bytes, bytes]:
    flags = 0
    for name in modifiers.lower().split(","):
        name = name.strip()
        if name:
            if name not in _MODIFIERS:
                raise MacError("Modifiers are cmd, shift, opt, ctrl")
            flags |= _MODIFIERS[name]
    if key.lower() in _KEYS:
        position, character = _KEYS[key.lower()]
    elif key == " ":
        position, character = _KEYS["space"]
    elif len(key) == 1 and _SHIFTED.get(key, key.lower()) in _CODES:
        base = _SHIFTED.get(key, key.lower())
        position = _CODES[base]
        if key in _SHIFTED or key.isupper() and not flags & 256:
            flags |= 512
        if flags & 512:
            shifted = {v: k for k, v in _SHIFTED.items()}
            character = ord(shifted.get(base, base.upper()))
        else:
            character = ord(base)
    else:
        raise MacError("Use a US keyboard character or named key. Use type_text for Mac Roman.")
    return number((position << 8) | character), number(flags)
