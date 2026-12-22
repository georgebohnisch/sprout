"""Discover the actual tools over stdio without starting a Mac or opening a port."""

import json
import tempfile
import unittest
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

from classic_mcp.__main__ import make_clients


class ServerTests(unittest.IsolatedAsyncioTestCase):
    async def test_generated_clients_discover_tools(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            key = b"a" * 32
            (root / "host.key").write_bytes(key)
            config = root / "targets.json"
            config.write_text('{"targets":{"local":{"host":"example.invalid","key":"host.key"}}}')
            clients = root / "test clients"
            make_clients(clients, config)
            for name in ("claude.json", "chatgpt/plugins/classic-mac/mcp.json"):
                data = (clients / name).read_text()
                self.assertNotIn(key.decode(), data)
                self.assertNotIn("example.invalid", data)
                entry = json.loads(data)["mcpServers"]["classic-mac"]
                params = StdioServerParameters(
                    command=entry["command"], args=entry["args"], cwd=directory
                )
                async with stdio_client(params) as (rx, tx), ClientSession(rx, tx) as client:
                    await client.initialize()
                    catalog = {t.name: t for t in (await client.list_tools()).tools}
                    self.assertEqual(len(catalog), 30)
                    self.assertTrue(catalog["classic_mac_screenshot"].annotations.readOnlyHint)
                    self.assertTrue(catalog["classic_mac_upload_file"].annotations.destructiveHint)
                    for tool in catalog.values():
                        self.assertTrue(tool.name.startswith("classic_mac_"))
                        self.assertTrue(tool.description)
                        fields = set(tool.inputSchema["properties"])
                        self.assertFalse(fields.intersection({"host", "port", "password"}))
                    error = await client.call_tool("classic_mac_ping", {"target": "missing"})
                    self.assertTrue(error.isError)
                    self.assertNotIn("example.invalid", error.content[0].text)
            with self.assertRaises(FileExistsError):
                make_clients(clients, config)
