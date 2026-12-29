"""Check the shipped MacBinary, independent of the Rez source and CMake outputs."""
import binascii
import re
import struct
from hashlib import sha256
from pathlib import Path

from PIL import Image

assert __debug__
art = Path("assets/fruit")
for name in ("bondi-blue", "blueberry", "lime", "grape", "strawberry", "tangerine"):
    assert b"<svg" in (art / f"{name}.svg").read_bytes()
    for size in (16, 32):
        with Image.open(art / f"{name}-{size}.png") as im:
            assert im.size == (size, size) and im.mode == "RGBA"
            im.verify()
print("PASS all six vector originals and twelve native-size PNG sources")


def u16(data, offset):
    return struct.unpack_from(">H", data, offset)[0]


def u32(data, offset):
    return struct.unpack_from(">I", data, offset)[0]


raw = Path("scratch/classic/Sprout.bin").read_bytes()
assert raw[1:8] == b"\x06Sprout" and raw[65:73] == b"APPLMcPk"
assert raw[73] & 0x20 and u16(raw, 124) == binascii.crc_hqx(raw[:124], 0)
data, length = struct.unpack_from(">II", raw, 83)
assert raw[128:128+data] == Path("scratch/classic/Sprout.APPL").read_bytes()
start = 128 + ((data+127) // 128) * 128
assert len(raw) == start + ((length+127) // 128) * 128
fork = raw[start:start+length]
body, table, nbytes, nmap = struct.unpack_from(">IIII", fork)
assert body+nbytes <= table and table+nmap == len(fork)
types = table + u16(fork, table+24)
resources = {}
for i in range(u16(fork, types)+1):
    kind, n, offset = struct.unpack_from(">4sHH", fork, types+2+i*8)
    for j in range(n+1):
        entry = types+offset+12*j
        key = kind.decode("mac_roman"), u16(fork, entry)
        at = body + (u32(fork, entry+4) & 0xffffff)
        end = at+4+u32(fork, at)
        assert key not in resources and end <= table
        resources[key] = fork[at+4:end]
assert b"Classic MCP" not in raw and b"ClassicMCP" not in raw
assert b'"name":"Sprout","title":"Sprout"' in raw[128:128+data]
assert b"About Sprout" in resources["MENU", 128]
assert b"About Sprout" in resources["DLOG", 143]
dialog_version, dialog_flags = struct.unpack(">HI", resources["dlgx", 143])
assert dialog_version == 0 and dialog_flags & 1, "About needs kDialogFlagsUseThemeBackground"
assert b"Sprout" in resources["cfrg", 0]
assert resources["McPk", 0] == b"\x06Sprout"
assert resources["BNDL", 128] == bytes.fromhex(
    "4d63506b 0000 0001 49434e23 0000 0000 0080 46524546 0000 0000 0080")
assert resources["FREF", 128] == b"APPL\0\0\0"
assert ("cfrg", 0) in resources and ("SIZE", 65535) in resources
version = re.search(r'^#define CLASSIC_VERSION "(\d+\.\d+\.\d+)"$',
                    Path("native/classic/version.h").read_text(), re.M).group(1)
major, minor, patch = version.split(".")
assert len(minor) == len(patch) == 1
vers = resources["vers", 1]
assert vers[:2] == bytes([int(major, 16), int(minor + patch, 16)])
assert ("Sprout " + version).encode("ascii") in vers
assert ("Version " + version).encode("ascii") in resources["DITL", 143]
print("PASS MacBinary CRC, data fork, bundle, creator, FREF, About theme flag and version")

family = resources["icns", 128]
assert family[:4] == b"icns" and len(family) == u32(family, 4)
at, parts = 8, {}
while at < len(family):
    name, length = struct.unpack_from(">4sI", family, at)
    assert length >= 8 and at+length <= len(family)
    parts[name.decode()] = family[at+8:at+length]
    at += length
for size, prefix, mono in [(16, "s", "ics#"), (32, "l", "ICN#")]:
    with Image.open(f"assets/sprout/mark-{size}.png") as image:
        assert image.mode == "RGBA" and image.size == (size, size)
        pixels = image.tobytes()
    assert set(pixels[3::4]) == {0, 255}
    n = size**2
    for tag, count in ((mono, n//4), ("ic"+prefix+"4", n//2), ("ic"+prefix+"8", n)):
        assert parts[tag] == resources[tag, 128] and len(parts[tag]) == count
    # Sprout uses separate pixel art at each size. Check exact QuickDraw
    # palette indices at 8 and 4 bits and the monochrome image bit.
    palette = {
        "ffffff": (0, 0, 0), "000000": (255, 15, 1), "99ff00": (77, 1, 0),
        "66cc00": (119, 8, 0), "ff9999": (14, 12, 0), "ff0033": (34, 3, 1),
        "cccccc": (43, 12, 0), "aaaaaa": (248, 12, 0), "66ccff": (114, 7, 0),
        "ffffcc": (1, 0, 0),
    }
    if size == 32:
        palette.update({"ffcc00": (11, 1, 0), "99ccff": (78, 12, 0),
                        "888888": (249, 13, 1), "3366ff": (162, 7, 1)})
    else:
        palette["6699ff"] = (120, 7, 1)
    indexed8, indexed4 = parts["ic"+prefix+"8"], parts["ic"+prefix+"4"]
    seen = set()
    for i, alpha in enumerate(pixels[3::4]):
        if alpha:
            color = pixels[i*4:i*4+3].hex()
            seen.add(color)
            nibble = (indexed4[i//2] >> (4 if i % 2 == 0 else 0)) & 15
            bit = (parts[mono][i//8] >> (7 - i % 8)) & 1
            assert (indexed8[i], nibble, bit) == palette[color]
    assert seen == palette.keys()
    mask = int.from_bytes(parts[mono][n//8:], "big")
    assert all(((mask >> (n-1-i)) & 1) == (a >= 128) for i, a in enumerate(pixels[3::4]))
    rgb = parts["i"+prefix+"32"]
    for i in range(3):
        assert rgb[i+1::4] == pixels[i::4]
    assert parts[prefix+"8mk"] == pixels[3::4]
print("PASS both indexed suites, one-bit masks and every full-color pixel and alpha in icns")
print("MacBinary SHA-256", sha256(raw).hexdigest())
