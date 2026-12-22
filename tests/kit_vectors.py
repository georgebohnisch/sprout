"""Independent host oracle for synthetic output from tests/kit_unit.c."""

import base64
import binascii
import io
import json
import re
import sys
from pathlib import Path

import jsonschema
from mcp.types import CallToolResult, ListToolsResult
from PIL import Image

assert __debug__
rows = [json.loads(line) for line in Path(sys.argv[1]).read_text().splitlines()]
catalog = ListToolsResult.model_validate(rows[0]["result"]).tools
assert rows[0]["id"] == 'a"b'
baseline = Path("classic_mcp/server.py").read_text()
expected = ["classic_mac_" + name for name in re.findall(r'@tool\("([a-z_]+)"', baseline)]
assert len(set(expected)) == 30
assert [t.name for t in catalog] == expected
for tool in catalog:
    jsonschema.Draft202012Validator.check_schema(tool.inputSchema)
    assert tool.inputSchema["additionalProperties"] is False
    assert tool.annotations is not None
replies = [CallToolResult.model_validate(r["result"]) for r in rows[1:-1]]
assert replies[0].content[0].text == "café\nMac\n9"
item = replies[1].content[0]
assert item.mimeType == "image/png"
png = base64.b64decode(item.data, validate=True)
assert png.count(b"IDAT") > 1
im = Image.open(io.BytesIO(png))
assert im.size == (128, 128) and im.mode == "RGB"
for y in range(128):
    for x in range(128):
        v = (y * 1237 + x * 239 + x * y * 13) & 32767
        samples = [(v >> shift) & 31 for shift in (10, 5, 0)]
        assert im.getpixel((x, y)) == tuple((s << 3) | (s >> 2) for s in samples)
header = base64.b64decode(rows[-1]["header"], validate=True)
assert len(header) == 128 and header[65:73] == b"TEXTttxt"
assert binascii.crc_hqx(header[:124], 0) == int.from_bytes(header[124:126], "big")
print("PASS 30 paired tool names, MCP schemas/results, 16384 PNG pixels and MacBinary CRC")
