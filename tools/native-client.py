#!/usr/bin/env python3
"""Test client only. No listener, bridge, original configuration, or LAN destinations."""

import argparse
import asyncio
import json
from importlib.metadata import version
from pathlib import Path

import httpx
from mcp import ClientSession
from mcp.client.streamable_http import streamable_http_client

URL = "http://127.0.0.1:19861/mcp"
REVISION = "2025-11-25"
EXPECTED = {"classic_mac_ping", "classic_mac_get_about"}
TOKEN = Path(__file__).resolve().parents[1] / "scratch/native/lab.token"


async def verify(off: bool) -> None:
    ticket = TOKEN.read_text().strip()
    assert len(ticket) == 64
    auth = {"Authorization": "Bearer " + ticket}
    seen = []

    async def record(resp: httpx.Response) -> None:
        req = resp.request
        if req.method == "POST":
            method = json.loads(req.content)["method"]
            seen.append((method, resp.status_code))
            print(f"{method}: HTTP {resp.status_code}", flush=True)

    async with httpx.AsyncClient(
        headers=auth,
        follow_redirects=False,
        trust_env=False,
        timeout=6,
        event_hooks={"response": [record]},
    ) as http:
        if off:
            try:
                response = await http.post(
                    URL,
                    json={"jsonrpc": "2.0", "id": 1, "method": "ping"},
                    headers={
                        "accept": "application/json, text/event-stream",
                        "mcp-protocol-version": REVISION,
                    },
                )
            except (httpx.NetworkError, httpx.RemoteProtocolError) as error:
                print("Endpoint closed:", type(error).__name__)
                return
            raise AssertionError(f"Endpoint still served HTTP {response.status_code}")
        print("MCP Python SDK", version("mcp"), URL, flush=True)
        async with (
            streamable_http_client(URL, http_client=http) as (rx, tx, session_id),
            ClientSession(rx, tx) as session,
        ):
            info = await session.initialize()
            print(info.serverInfo.name, info.protocolVersion, flush=True)
            assert info.serverInfo.name == "native-os9-lab"
            assert info.protocolVersion == REVISION and session_id() is None
            assert info.capabilities.tools
            await session.send_ping()
            catalog = (await session.list_tools()).tools
            assert len(catalog) == 2 and {t.name for t in catalog} == EXPECTED
            for tool in catalog:
                print(tool.name, flush=True)
                assert tool.annotations.readOnlyHint and not tool.annotations.destructiveHint
            pong = await session.call_tool("classic_mac_ping", {})
            assert not pong.isError and pong.content[0].text == "pong"
            print(pong.content[0].text, flush=True)
            readings = []
            for _ in range(2):
                about = await session.call_tool("classic_mac_get_about", {})
                print(about.content[0].text, flush=True)
                assert not about.isError
                data = about.structuredContent
                assert data and data["os"] == "9.2.1" and data["ramKiB"] == 96 * 1024
                readings.append(data["ticks"])
                await asyncio.sleep(0.25)
            assert readings[1] > readings[0]
        assert ("notifications/initialized", 202) in seen
        assert ("tools/list", 200) in seen
        print("PASS native MCP lifecycle, discovery, calls and advancing guest clock")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--expect-off", action="store_true")
    args = parser.parse_args()
    if not __debug__:
        raise SystemExit("Tests require assertions enabled")
    asyncio.run(asyncio.wait_for(verify(args.expect_off), 35))
