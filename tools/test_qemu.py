#!/usr/bin/env python3
"""Exercise the full MCP catalog on a disposable OS 9.2.1 QEMU snapshot."""

import argparse
import asyncio
import base64
import io
import secrets
import shutil
import sys
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client
from PIL import Image

from classic_mcp.wire import Fleet


async def exercise(config: Path, volume: str, binary: Path):
    fleet = Fleet.load(config)
    mac = fleet.get(None)
    if (mac.host, mac.port) != ("127.0.0.1", 19850) or not fleet.exchange:
        raise ValueError("Requires the local test VM on port 19850 and a private exchange folder")
    nonce = secrets.token_hex(4)
    directory = f"{volume.rstrip(':')}:MCP Test {nonce}"
    source = directory + ":Example.c"
    text = "/* café */\nint main(void) { return 9; }\n"
    app = directory + ":Test App"
    data_in = f"source-{nonce}.bin"
    data_out = f"returned-{nonce}.bin"
    shutil.copyfile(binary, fleet.exchange / data_in)
    params = StdioServerParameters(
        command=sys.executable, args=["-I", "-m", "classic_mcp", "--config", str(config.resolve())]
    )
    async with stdio_client(params) as (rx, tx), ClientSession(rx, tx) as session:
        await session.initialize()
        listing = await session.list_tools()
        remaining = {tool.name for tool in listing.tools}

        async def call(name, /, **kwargs):
            full = "classic_mac_" + name
            response = await session.call_tool(full, kwargs)
            if response.isError:
                raise AssertionError(f"{name} failed: {response.content[0].text}")
            print(f"PASS {name}", flush=True)
            remaining.discard(full)
            item = response.content[0]
            return item.text if item.type == "text" else base64.b64decode(item.data)

        async def front(app_name):
            for _ in range(12):
                if f"Front: {app_name}," in await call("heartbeat"):
                    return
                await asyncio.sleep(0.3)
            raise AssertionError(f"{app_name} never came forward")

        assert "pong" in await call("list_targets")
        assert await call("ping") == "pong"
        assert "Mac OS 9" in await call("get_about")
        assert "Finder" in await call("list_processes")
        assert volume.lower().rstrip(":") + ":" in (await call("get_volumes")).lower()
        assert "SimpleText" not in await call("list_processes"), "Start with SimpleText closed"
        await call("create_folder", path=directory)
        await call("write_text", path=source, text=text)
        assert await call("read_text", path=source) == text
        await call("upload_file", filename=data_in, path=app)
        assert "APPL/CMCP" in await call("list_folder", path=directory + ":")
        await call("download_file", filename=data_out, path=app)
        before, after = [path.read_bytes() for path in (binary, fleet.exchange / data_out)]
        assert before[128:] == after[128:] and before[65:73] == after[65:73]
        await call("launch_app", creator="ttxt")
        await front("SimpleText")
        await call("send_appleevent", app="SimpleText", event="oapp")
        await call("open_document", app="SimpleText", path=source)
        await asyncio.sleep(0.5)
        assert "Example.c" in await call("list_windows")
        assert "Example.c" in await call("get_front_window")
        assert "Edit" in await call("list_menus")
        assert "Select All" in await call("get_menu_items", menu="Edit")
        await call("mouse_move", x=12, y=52)
        await call("click", x=14, y=53)
        await call("mouse_drag", x1=9, y1=52, x2=63, y2=52)
        await call("menu_select", menu="Edit", item="Select All")
        await call("key_press", key="c", modifiers="cmd")
        await asyncio.sleep(0.2)
        assert (await call("get_clipboard")).strip() == text.strip()
        await call("set_clipboard", text="Classic MCP")
        await asyncio.sleep(0.2)
        assert await call("get_clipboard") == "Classic MCP"
        await front("SimpleText")
        await call("quit_app", name="SimpleText")
        await asyncio.sleep(0.6)
        await call("activate_app", name="Finder")
        await front("Finder")
        await call("launch_app", path=f"{volume.rstrip(':')}:Applications (Mac OS 9):SimpleText")
        await front("SimpleText")
        await asyncio.sleep(0.4)
        await call("type_text", text="Testing Classic MCP")
        await call("key_press", key="a", modifiers="cmd")
        await call("key_press", key="c", modifiers="cmd")
        await asyncio.sleep(0.3)
        assert await call("get_clipboard") == "Testing Classic MCP"
        for step in (1, 2, 4):
            shot = await call("screenshot", width=600, height=300, step=step)
            image = Image.open(io.BytesIO(shot))
            assert image.size == (600 // step, 300 // step) and image.format == "PNG"
            image.verify()
        assert not remaining, remaining
        print(f"Passed all {len(listing.tools)} tools. Discard this test snapshot when finished.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("config", type=Path)
    parser.add_argument("--volume", default="Untitled")
    parser.add_argument("--binary", type=Path, default=Path("scratch/build/ClassicMCP.bin"))
    args = parser.parse_args()
    asyncio.run(exercise(args.config, args.volume, args.binary))
