"""Check the shipped MacBinary, independent of the Rez source and CMake outputs."""
import binascii
import re
import struct
import sys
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

# The inactive override starts with exactly the original suite and no icns
# which could take priority over the indexed artwork in the Finder.
custom = -16455 & 65535
assert not raw[73] & 4 and ("icns", custom) not in resources
for kind in ("ICN#", "ics#", "icl4", "ics4", "icl8", "ics8"):
    assert resources[kind, custom] == resources[kind, 128]
names = resources["STR#", 128]
assert u16(names, 0) == 14
offset, labels = 2, []
for i in range(14):
    n = names[offset]
    labels.append(names[offset+1:offset+1+n].decode("mac_roman"))
    offset += n+1
assert labels == ["Classic", "Bondi Blue", "Blueberry", "Grape", "Strawberry", "Tangerine",
                  "Lime", "Indigo", "Ruby", "Sage", "Graphite", "Snow", "Blue Dalmatian",
                  "Flower Power"]
for kind in ("icl8", "ics8"):
    assert len({resources[kind, i] for i in range(128, 142)}) == 14
for rid, label in enumerate(labels[1:], 129):
    for size, prefix, mono in [(16, "s", "ics#"), (32, "l", "ICN#")]:
        with Image.open(f"assets/sprout/flavors/{label.replace(' ', '-')}-{size}.png") as image:
            assert image.mode == "RGBA" and image.size == (size, size)
            pixels = image.tobytes()
        mask = resources[mono, rid][size*size//8:]
        assert len(resources["ic"+prefix+"4", rid]) == size*size//2
        indexed = resources["ic"+prefix+"8", rid]
        assert len(indexed) == size*size
        for i, index in enumerate(indexed):
            visible = (mask[i//8] >> (7 - i % 8)) & 1
            assert pixels[i*4+3] == 255*visible
            if visible:
                r, g, b = pixels[i*4:i*4+3]
                if r == g == b and r % 51:
                    expected = 245 + [238, 221, 187, 170, 136, 119, 85, 68, 34, 17].index(r)
                else:
                    assert r % 51 == g % 51 == b % 51 == 0
                    expected = 255 if not (r or g or b) else 215 - (r*36+g*6+b)//51
                assert index == expected, (label, size, i)
print("PASS 14 Appearance choices, inactive Finder slots and 26 native-size flavor drawings")
print("MacBinary SHA-256", sha256(raw).hexdigest())


def check_guest():
    """Compare opaque pixels in actual OS 9 windows with the native drawings."""
    def screen(name):
        return Image.open(f"scratch/classic/{name}.png").convert("RGB")

    def match(image, choice, x, y, size):
        stem = "mark" if choice == 0 else "flavors/" + labels[choice].replace(" ", "-")
        with Image.open(f"assets/sprout/{stem}-{size}.png") as icon:
            for dy in range(size):
                for dx in range(size):
                    r, g, b, alpha = icon.getpixel((dx, dy))
                    if alpha:
                        assert image.getpixel((x+dx, y+dy)) == (r, g, b), (choice, x, y, dx, dy)

    # QMP captures use the English regression guest's Platinum layout.
    locked = screen("locked")
    message = locked.crop((117, 361, 508, 386))
    assert any(r > 120 and g < 80 and b < 80
               for color_count, (r, g, b) in message.getcolors(256)), "No read-only error"
    draft = screen("draft")
    assert draft.getpixel((335, 160)) == (0, 51, 153), "Blueberry not selected"
    for i in range(14):
        match(locked, i, 153 + 96*(i % 4) + (96 if i >= 12 else 0), 123 + 59*(i//4), 32)
    for scene, choice in (("selected", 2), ("classic", 0)):
        finder = screen(scene+"-finder")
        match(finder, choice, 29, 72, 32)
        opened = screen(scene+"-relaunch")
        match(opened, choice, opened.width-81, 2, 16)
        match(opened, choice, opened.width//2-159, opened.height//4-17, 32)
    match(screen("selected-about"), 2, opened.width//2-159, opened.height//4-17, 32)
    print("PASS guest read-only error, 14 previews, selection, About, Finder and Application menu")


if sys.argv[1:] == ["--guest"]:
    check_guest()
