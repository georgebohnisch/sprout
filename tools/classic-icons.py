"""Host-only Rez input for the OS 9 application. Never scale one icon into the other."""
import binascii
import itertools
import struct
import sys
from functools import lru_cache
from pathlib import Path

# Macintosh system color tables, in QuickDraw pixel-value order.
SMALL = [tuple(bytes.fromhex(s)) for s in (
    "ffffff", "ffff00", "ff6600", "dd0000", "ff0099", "330099", "0000dd", "0099ff",
    "00aa00", "006600", "663300", "996633", "cccccc", "888888", "444444", "000000",
)]
LARGE = list(itertools.product(range(255, -1, -51), repeat=3))[:-1]
for components in ((1, 0, 0), (0, 1, 0), (0, 0, 1), (1, 1, 1)):
    for v in (238, 221, 187, 170, 136, 119, 85, 68, 34, 17):
        LARGE.append(tuple(c * v for c in components))
LARGE.append((0, 0, 0))


@lru_cache(None)
def index(rgb, depth):
    palette = SMALL if depth == 4 else LARGE
    return min(range(len(palette)), key=lambda i: sum((a-b)**2 for a, b in zip(rgb, palette[i])))


def packed(values, depth):
    word = 0
    for i, v in enumerate(values, 1):
        word = (word << depth) | v
        if i * depth % 8 == 0:
            yield word
            word = 0


def element(kind, payload):
    return struct.pack(">4sI", kind.encode("ascii"), 8 + len(payload)) + payload


# Resource IDs are stable. The selected face is a per-file Finder override.
FLAVORS = ("Classic", "Bondi Blue", "Blueberry", "Grape",
           "Strawberry", "Tangerine", "Lime", "Indigo",
           "Ruby", "Sage", "Graphite", "Snow", "Blue Dalmatian", "Flower Power")


def resources():
    # Creator version zero. BNDL maps local icon 0 and FREF 0 to resource 128.
    yield "McPk", 0, b"\x06Sprout"
    yield "BNDL", 128, struct.pack(">4sHH", b"McPk", 0, 1) + b"".join(
        struct.pack(">4sHHH", kind, 0, 0, 128) for kind in (b"ICN#", b"FREF"))
    yield "FREF", 128, b"APPL\0\0\0"
    names = [name.encode("mac_roman") for name in FLAVORS]
    yield "STR#", 128, struct.pack(">H", len(names)) + b"".join(
        bytes([len(name)]) + name for name in names)
    for offset, name in enumerate(FLAVORS):
        stem = "mark" if not offset else "flavors/" + name.replace(" ", "-")
        yield from artwork(stem, 128 + offset)


def artwork(stem, rid):
    from PIL import Image
    family = bytearray()
    for size, letter, mono in [(32, "l", "ICN#"), (16, "s", "ics#")]:
        with Image.open(f"assets/sprout/{stem}-{size}.png") as image:
            if image.mode != "RGBA" or image.size != (size, size):
                raise ValueError("Expected a native-size RGBA icon")
            pixels = list(image.get_flattened_data() if hasattr(image, "get_flattened_data")
                          else image.getdata())
        visible = [a >= 128 for r, g, b, a in pixels]
        black = [v and 299*r + 587*g + 114*b < 150000
                 for (r, g, b, _), v in zip(pixels, visible)]
        suite = {mono: bytes(packed(black + visible, 1))}
        for depth in (4, 8):
            indices = (index(p[:3], depth) if v else 0 for p, v in zip(pixels, visible))
            suite[f"ic{letter}{depth}"] = bytes(packed(indices, depth))
        for kind, payload in suite.items():
            yield kind, rid, payload
            if rid == 128:
                # Fixed-size slots for Finder's custom icon. No fork resizing
                # or changes to the application's bundle when switching.
                yield kind, -16455, payload
            family += element(kind, payload)
        # All flavors are lossless on the Mac 8-bit palette. Avoid storing
        # a second true-color copy of each alternative drawing.
        if rid != 128:
            continue
        # Uncompressed xRGB, with the original separate 8-bit coverage mask.
        family += element(f"i{letter}32", b"".join(bytes((0, r, g, b)) for r, g, b, a in pixels))
        family += element(f"{letter}8mk", bytes(a for r, g, b, a in pixels))
    if rid == 128:
        yield "icns", rid, element("icns", family)


def mark_bundle():
    # Retro68's generic MacBinary writer does not set Finder's hasBundle bit.
    path = Path("scratch/classic/Sprout.bin")
    raw = bytearray(path.read_bytes())
    if raw[65:73] != b"APPLMcPk" or int.from_bytes(raw[124:126], "big") != binascii.crc_hqx(raw[:124], 0):
        raise ValueError("Unexpected MacBinary header")
    raw[73] |= 0x20
    raw[124:126] = binascii.crc_hqx(raw[:124], 0).to_bytes(2, "big")
    path.write_bytes(raw)


if __name__ == "__main__":
    if sys.argv[1:] == ["--mark-bundle"]:
        mark_bundle()
    elif not sys.argv[1:]:
        for typ, rid, data in resources():
            print(f"data '{typ}' ({rid}, purgeable) {{")
            for start in range(0, len(data), 32):
                print('    $"' + data[start:start+32].hex() + '"')
            print("};")
    else:
        raise SystemExit("Usage: classic-icons.py [--mark-bundle]")
