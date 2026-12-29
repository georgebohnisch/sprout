"""Check the shipped MacBinary, independent of the Rez source and CMake outputs."""
from pathlib import Path
import binascii
import struct
import sys
from hashlib import sha256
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

raw = Path("scratch/classic/ClassicMCP.bin").read_bytes()
u16 = lambda b, p: struct.unpack_from(">H", b, p)[0]
u32 = lambda b, p: struct.unpack_from(">I", b, p)[0]
assert raw[1:13] == b"\x0bClassic MCP" and raw[65:73] == b"APPLMcPk"
assert raw[73] & 0x20 and u16(raw, 124) == binascii.crc_hqx(raw[:124], 0)
data, length = struct.unpack_from(">II", raw, 83)
assert raw[128:128+data] == Path("scratch/classic/ClassicMCP.APPL").read_bytes()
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
assert resources["McPk", 0] == b"\x0bClassic MCP"
assert resources["BNDL", 128] == bytes.fromhex(
    "4d63506b 0000 0001 49434e23 0000 0000 0080 46524546 0000 0000 0080")
assert resources["FREF", 128] == b"APPL\0\0\0"
assert ("cfrg", 0) in resources and ("SIZE", 65535) in resources
assert b"Classic MCP 0.4.9" in resources["vers", 1]
print("PASS MacBinary CRC, original data fork, resource map, bundle, creator, FREF and version")

family = resources["icns", 128]
assert family[:4] == b"icns" and len(family) == u32(family, 4)
at, parts = 8, {}
while at < len(family):
    name, length = struct.unpack_from(">4sI", family, at)
    assert length >= 8 and at+length <= len(family)
    parts[name.decode()] = family[at+8:at+length]
    at += length
for size, prefix, mono in [(16, "s", "ics#"), (32, "l", "ICN#")]:
    path = art / f"bondi-blue-{size}.png"
    pixels = Image.open(path).tobytes()
    n = size**2
    for tag, count in ((mono, n//4), ("ic"+prefix+"4", n//2), ("ic"+prefix+"8", n)):
        assert parts[tag] == resources[tag, 128] and len(parts[tag]) == count
        assert len(set(parts[tag])) > 2
    mask = int.from_bytes(parts[mono][n//8:], "big")
    assert all(((mask >> (n-1-i)) & 1) == (a >= 128) for i, a in enumerate(pixels[3::4]))
    rgb = parts["i"+prefix+"32"]
    for i in range(3):
        assert rgb[i+1::4] == pixels[i::4]
    assert parts[prefix+"8mk"] == pixels[3::4]
print("PASS both indexed suites, one-bit masks and every full-color pixel and alpha in icns")
print("MacBinary SHA-256", sha256(raw).hexdigest())
