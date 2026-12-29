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


def resources():
    from PIL import Image
    # Creator version zero. BNDL maps local icon 0 and FREF 0 to resource 128.
    yield "McPk", 0, b"\x0bClassic MCP"
    yield "BNDL", 128, struct.pack(">4sHH", b"McPk", 0, 1) + b"".join(
        struct.pack(">4sHHH", kind, 0, 0, 128) for kind in (b"ICN#", b"FREF"))
    yield "FREF", 128, b"APPL\0\0\0"
    family = bytearray()
    for size, letter, mono in [(32, "l", "ICN#"), (16, "s", "ics#")]:
        with Image.open(f"assets/fruit/bondi-blue-{size}.png") as image:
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
            yield kind, 128, payload
            family += element(kind, payload)
        # Uncompressed xRGB, with the original separate 8-bit coverage mask.
        family += element(f"i{letter}32", b"".join(bytes((0, r, g, b)) for r, g, b, a in pixels))
        family += element(f"{letter}8mk", bytes(a for r, g, b, a in pixels))
    yield "icns", 128, element("icns", family)


def mark_bundle():
    # Retro68's generic MacBinary writer does not set Finder's hasBundle bit.
    path = Path("scratch/classic/ClassicMCP.bin")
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
