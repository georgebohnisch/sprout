#!/usr/bin/env python3
"""Read-only test through a real stdio MCP session. Use --png to save a screenshot."""

import argparse
import asyncio
import base64
import sys
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


async def probe(config: Path, target: str | None, png: Path | None):
    server = StdioServerParameters(
        command=sys.executable, args=["-I", "-m", "classic_mcp", "--config", str(config.resolve())]
    )
    async with stdio_client(server) as (recv, send), ClientSession(recv, send) as session:
        await session.initialize()
        listing = await session.list_tools()
        print(f"Discovered {len(listing.tools)} tools")
        for name in ["ping", "get_about", "get_volumes", "screenshot"]:
            args = {"target": target} if target else {}
            if name == "screenshot" and not png:
                args["step"] = 4
            reply = await session.call_tool("classic_mac_" + name, args)
            if reply.isError:
                print(reply.content[0].text, file=sys.stderr)
                return 1
            item = reply.content[0]
            if name == "screenshot":
                image = base64.b64decode(item.data, validate=True)
                if item.mimeType != "image/png" or not image.startswith(b"\x89PNG\r\n\x1a\n"):
                    raise ValueError("Expected MCP PNG image")
                print(f"PNG received ({len(image)} bytes)")
                if png:
                    with png.open("xb") as output:
                        output.write(image)
            else:
                print(item.text)
                if name == "ping" and item.text != "pong":
                    return 1
        return 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("config", type=Path)
    parser.add_argument("--target")
    parser.add_argument("--png", type=Path)
    args = parser.parse_args()
    sys.exit(asyncio.run(probe(args.config, args.target, args.png)))
