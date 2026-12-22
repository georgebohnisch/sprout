"""Verify only ToolBench's fixed status marks in the private QMP screenshot."""

import json
import re
from pathlib import Path

from PIL import Image

if not __debug__:
    raise SystemExit("Run with assertions enabled")
names = re.findall(r'@tool\("([a-z_]+)"', Path("classic_mcp/server.py").read_text())
assert len(names) == len(set(names)) == 30
# Coordinates are for the fixed 1024 x 768 Mac OS 9.2.1 test layout.
# No OCR, output images or other guest information are collected.
with Image.open("scratch/bench/check.png") as image:
    assert image.size == (1024, 768)

    def mark(x, y):
        center = image.getpixel((88 + x, 74 + y))[:3]
        return max(center) < 16

    assert mark(42, 401) and not mark(110, 401), "Expected the test swatch"
    missing = [
        name
        for i, name in enumerate(names)
        if not mark(14 + (i // 15) * 384, 55 + (i % 15) * 22)
    ]
    assert not missing, f"Missing pass marks for {missing}"
    assert mark(10, 20) and not mark(16, 20), "Offline run or extra checks incomplete"
print(json.dumps({"offline_guest": "passed", "tools": names, "count": len(names)}))
