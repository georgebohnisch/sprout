#!/usr/bin/env python3
"""MCP SDK and TLS checks against only the single-use SecureMac QEMU instance."""
import argparse
import asyncio
import base64
import binascii
import http.client
import io
import json
import os
import re
import secrets
import socket
import ssl
import struct
import subprocess
import time
from importlib.metadata import version
from pathlib import Path

import httpx
from mcp import ClientSession
from mcp.client.streamable_http import streamable_http_client
from PIL import Image

HOST, PORT = "127.0.0.1", 19862
URL = f"https://{HOST}:{PORT}/mcp"
HERE = Path(__file__).resolve().parents[1] / "scratch/secure"
name = (HERE / "live").read_text().strip()
assert re.fullmatch(r"run-[a-zA-Z0-9]{8}", name)
RUN = HERE / name
assert not RUN.is_symlink() and not RUN.stat().st_mode & 0o077
VERSION = "2025-11-25"
HEADERS = {"Accept": "application/json, text/event-stream",
           "Content-Type": "application/json", "MCP-Protocol-Version": VERSION}
PING = {"jsonrpc": "2.0", "id": 5, "method": "tools/call",
        "params": {"name": "classic_mac_ping"}}


def context(client="client", *, trusted=True, old=False):
    c = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    if trusted:
        c.load_verify_locations(cafile=str(RUN / "ca.crt"))
    if client:
        c.load_cert_chain(RUN / f"{client}.crt", RUN / f"{client}.key")
    if old:
        c.maximum_version = ssl.TLSVersion.TLSv1_2
    else:
        c.minimum_version = ssl.TLSVersion.TLSv1_3
    c.set_alpn_protocols(["http/1.1"])
    return c


def opened(c, hostname=HOST):
    with socket.create_connection((HOST, PORT), timeout=10) as raw:
        return c.wrap_socket(raw, server_hostname=hostname, suppress_ragged_eofs=False)


def off():
    try:
        with opened(context()):
            raise AssertionError("Server completed TLS without consent")
    except (ssl.SSLEOFError, ConnectionResetError, ConnectionRefusedError):
        print("PASS no TLS server")


def request(payload=PING, **headers):
    con = http.client.HTTPSConnection(HOST, PORT, context=context(), timeout=15)
    try:
        con.connect()
        assert con.sock.version() == "TLSv1.3"
        assert con.sock.cipher()[0] == "TLS_CHACHA20_POLY1305_SHA256"
        assert con.sock.selected_alpn_protocol() == "http/1.1"
        con.request("POST", "/mcp", payload if isinstance(payload, bytes) else json.dumps(payload),
                    {**HEADERS, **headers})
        res = con.getresponse()
        assert res.getheader("Cache-Control") == "no-store"
        return res.status, res.read()
    finally:
        con.close()


def ping():
    status, body = request()
    assert status == 200 and json.loads(body)["result"]["content"][0]["text"] == "pong"
    print("PASS TLS 1.3, ChaCha20-Poly1305, verified certificates, ALPN http/1.1, pong")


def guards():
    ping()
    con = http.client.HTTPSConnection(HOST, PORT, context=context(), timeout=12)
    con.connect()
    original = con.sock
    for i in range(16):
        con.request("POST", "/mcp", json.dumps(dict(PING, id=i)), dict(HEADERS, Connection="keep-alive"))
        assert con.sock is original
        res = con.getresponse()
        assert res.getheader("Connection") == ("keep-alive" if i < 15 else "close")
        assert res.status == 200 and json.loads(res.read())["id"] == i
    assert con.sock is None
    con.close()
    print("PASS 16 sequential requests on one connection then clean rotation", flush=True)
    with opened(context()) as s:
        s.sendall(b"POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:19862\r\n")
        reply = http.client.HTTPResponse(s)
        reply.begin()
        assert reply.status == 408 and not reply.read()
    print("PASS incomplete request timed out with no tool reply", flush=True)
    body = json.dumps(PING).encode()
    req = (f"POST /mcp HTTP/1.1\r\nHost: {HOST}:{PORT}\r\nContent-Length: {len(body)}\r\n"
           + "".join(f"{k}: {v}\r\n" for k, v in HEADERS.items()) + "\r\n").encode() + body

    def denied(label, **options):
        try:
            with opened(context(**options)) as s:
                s.sendall(req)
                assert not s.recv(1), "received application data"
        except (ssl.SSLError, ConnectionResetError, BrokenPipeError) as e:
            assert not isinstance(e, ssl.SSLCertVerificationError), "test didn't trust the lab server"
        print("PASS refused", label, flush=True)

    for label, options in (("wrong hostname", {"hostname": "invalid.test"}),
                           ("unknown issuer", {"trusted": False})):
        try:
            with opened(context(trusted=options.get("trusted", True)), options.get("hostname", HOST)):
                raise AssertionError("client accepted invalid server certificate")
        except ssl.SSLCertVerificationError:
            print("PASS client verification rejected", label, flush=True)

    denied("no client certificate", client=None)
    denied("untrusted client", client="outsider")
    denied("same authority, different valid client", client="other")
    denied("TLS 1.2", old=True)
    # A plaintext client must never reach HTTP or see any tool result.
    with socket.create_connection((HOST, PORT), timeout=12) as s:
        s.sendall(req)
        try:
            first = s.recv(1024)
            assert not first or (first[0] == 21 and b"HTTP" not in first)
        except ConnectionResetError:
            pass
    print("PASS no plaintext fallback", flush=True)

    for headers in ({"Host": "invalid.test"}, {"Origin": "https://invalid.test"},
                    {"Authorization": "Bearer dummy"}):
        assert request(**headers)[0] == 403
    assert request(b'{}{}')[0] == 400
    assert request(b" " * 49153)[0] == 413
    for params in ({"name": "classic_mac_ping", "arguments": {"target": "remote"}},
                   {"name": "classic_mac_read_text", "arguments": {"path": "Run Keys:Private"}}):
        status, data = request(dict(PING, params=params))
        assert status == 200 and json.loads(data)["error"]["code"] == -32602
    print("PASS Host, Origin, bearer, framing, limits, target and key paths", flush=True)
    ping()


def macbinary(data, resources):
    h = bytearray(128)
    h[1:7] = b"\x05Forks"
    h[65:73] = b"TEXTTst9"
    h[83:91] = struct.pack(">II", len(data), len(resources))
    h[122:124] = bytes([129, 129])
    h[124:126] = struct.pack(">H", binascii.crc_hqx(h[:124], 0))
    return bytes(h) + data + bytes(-len(data) % 128) + resources + bytes(-len(resources) % 128)


async def exercise(session):
    info = await session.initialize()
    assert info.serverInfo.name == "classic-mac-https" and info.protocolVersion == VERSION
    assert info.capabilities.tools
    await session.send_ping()
    catalog = (await session.list_tools()).tools
    names = {t.name for t in catalog}
    assert len(names) == len(catalog) == 30
    assert all(t.inputSchema["additionalProperties"] is False for t in catalog)
    print("PASS Python MCP", version("mcp"), VERSION, "initialize, ping, 30 schemas", flush=True)
    seen = set()
    times = []

    async def call(tool, *, fails=False, **kwargs):
        tool = "classic_mac_" + tool
        assert tool in names
        start = time.monotonic()
        reply = await session.call_tool(tool, kwargs)
        times.append((time.monotonic() - start) * 1000)
        assert bool(reply.isError) == fails, tool
        assert len(reply.content) == 1
        if not fails:
            seen.add(tool)
        if reply.structuredContent:
            return reply.structuredContent
        obj = reply.content[0]
        return obj.text if obj.type == "text" else obj

    async def front(app):
        for _ in range(8):
            if f"Front: {app}," in await call("heartbeat"):
                return
            await asyncio.sleep(.15)
        raise AssertionError("Wrong foreground app, stopping input checks")

    assert await call("list_targets") == "local: pong"
    assert await call("ping", target="local") == "pong"
    about = await call("get_about")
    assert "Mac OS 9.2.1" in about and "98304 KiB" in about
    volumes = await call("get_volumes")
    assert "MCP TLS:" in volumes and "untitled:" in volumes.lower() and "Run Keys" not in volumes
    assert "ToolTarget" not in await call("list_processes")
    await front("SecureMac")
    for step in [1, 2, 4]:
        img = await call("screenshot", x=60, y=164, width=128, height=32, step=step)
        assert img.type == "image" and img.mimeType == "image/png"
        with Image.open(io.BytesIO(base64.b64decode(img.data, validate=True))) as decoded:
            assert decoded.format == "PNG" and decoded.size == (128 // step, 32 // step)
            row = bytes(3 * 64 // step) + b"\xff" * (3 * 64 // step)
            assert decoded.convert("RGB").tobytes() == row * (32 // step)
    scrap = "TLS test café\n"
    await call("set_clipboard", text=scrap)
    assert await call("get_clipboard") == scrap
    print("PASS machine, volumes, processes, synthetic PNG at 1/2/4, clipboard", flush=True)

    directory = "Untitled:TLS " + secrets.token_hex(5)
    source = directory + ":Source.c"
    dest = directory + ":Forks"
    await call("create_folder", path=directory)
    await call("write_text", path=source, text="café\r\nline 2")
    await call("write_text", path=source, text="replacement", fails=True)
    assert await call("read_text", path=source) == "café\nline 2"
    assert await call("read_text", path=source, offset=5, length=4) == "line"
    assert "Source.c" in await call("list_folder", path=directory + ":")
    data = bytes((i * 23 + 9) & 255 for i in range(33001))
    resources = bytes((i * 17 + 1) & 255 for i in range(157))
    sample = macbinary(data, resources)

    async def upload(start, fails=False):
        block = sample[start:start+32768]
        out = await call("upload_file", path=dest, filename="test.bin", offset=start,
                         total=len(sample), data=base64.b64encode(block).decode(), fails=fails)
        if not fails:
            assert out["total"] == len(sample) and out["nextOffset"] == start + len(block)
            assert out["eof"] == (start + len(block) == len(sample))

    async def download(expected):
        output = bytearray()
        while True:
            out = await call("download_file", path=dest, filename="test.bin",
                             offset=len(output), length=32768)
            assert out["macbinary"] and out["total"] == len(expected)
            block = base64.b64decode(out["data"], validate=True)
            assert 0 < len(block) <= 32768
            output.extend(block)
            assert out["nextOffset"] == len(output) <= len(expected)
            if out["eof"]:
                break
        assert output == expected

    await upload(0)
    await upload(32767, fails=True)
    assert "Forks\t" not in await call("list_folder", path=directory + ":")
    await upload(32768)
    listing = await call("list_folder", path=directory + ":")
    assert "TEXT/Tst9" in listing and "33001 + 157 bytes" in listing and "Kit-" not in listing
    await download(sample)
    await call("download_file", filename="raw", path=dest, macbinary=False, fails=True)
    await call("write_text", path=dest, text="New", overwrite=True)
    await download(macbinary(b"New", resources))
    print("PASS text, protected overwrite, staging, 32 KiB block, byte-exact MacBinary and preserved resource fork", flush=True)

    await call("launch_app", path="MCP TLS:ToolTarget")
    await front("ToolTarget")
    assert "Fixture O" in await call("list_windows")
    title = await call("get_front_window")
    assert "Fixture O" in title
    assert "File" in await call("list_menus")
    assert "Mark\tM" in await call("get_menu_items", menu="File")
    await call("send_appleevent", app="ToolTarget", event="oapp")
    await call("open_document", path=source, app="ToolTarget")
    await front("ToolTarget")
    await call("menu_select", menu="File", item="Mark")
    await call("mouse_move", x=403, y=202)
    assert "pointer 403,202" in await call("heartbeat")
    await call("click", x=245, y=222)
    await call("mouse_drag", x1=270, y1=240, x2=376, y2=280)
    await front("ToolTarget")
    await call("type_text", text="Hello 9")
    await call("key_press", key="return")
    after = await call("get_front_window")
    events = 2 if "Fixture O1" in title else 1
    assert f"Fixture O{events} D1 M1 C1 G1 K1 T7" in after
    await call("activate_app", name="SecureMac")
    await front("SecureMac")
    await call("activate_app", name="ToolTarget")
    await front("ToolTarget")
    await call("quit_app", name="ToolTarget")
    for _ in range(8):
        if "ToolTarget" not in await call("list_processes"):
            break
        await asyncio.sleep(.15)
    else:
        raise AssertionError("Fixture failed to exit")
    await front("SecureMac")
    assert seen == names
    print("PASS fixture received open, document, menu, click, drag, Return, text and quit")
    print("PASS all 30 via HTTPS,", len(times), "calls, median", round(sorted(times)[len(times)//2]), "ms")


async def suite():
    assert not (RUN / "private.iso").exists(), "Detach key media first"
    async with (httpx.AsyncClient(verify=context(), trust_env=False, timeout=20, follow_redirects=False) as http,
                streamable_http_client(URL, http_client=http) as (rx, tx, session_id),
                ClientSession(rx, tx) as session):
        await exercise(session)
        assert session_id() is None


def tools():
    asyncio.run(asyncio.wait_for(suite(), 180))


def stop():
    """Revoke consent during a verified but unfinished request."""
    ping()
    status, content = request(dict(PING, params={"name": "classic_mac_heartbeat"}))
    assert status == 200 and b"Front: SecureMac," in content
    with opened(context()) as s:
        s.sendall(b"POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:19862\r\n")
        time.sleep(.4)
        started = time.monotonic()
        subprocess.run(["node", HERE.parents[1] / "tools/native-qmp.mjs", "quit-app"],
                       env=dict(os.environ, NATIVE_SECURE="1"), check=True, timeout=3)
        s.settimeout(1)
        try:
            assert not s.recv(1)
        except (ssl.SSLEOFError, ConnectionResetError):
            pass
        assert time.monotonic() - started < 3
    print("PASS Command-Q closed the unfinished request without application data")
    off()


async def large_file():
    """Measure the actual MCP path with enough chunks to force TLS rotation."""
    assert not (RUN / "private.iso").exists()
    async with (httpx.AsyncClient(verify=context(), trust_env=False, timeout=20, follow_redirects=False) as http,
                streamable_http_client(URL, http_client=http) as (rx, tx, _),
                ClientSession(rx, tx) as session):
        info = await session.initialize()
        assert info.serverInfo.name == "classic-mac-https"
        directory = "Untitled:Large " + secrets.token_hex(5)
        made = await session.call_tool("classic_mac_create_folder", {"path": directory})
        assert not made.isError
        args = {"path": directory + ":Forks", "filename": "test.bin", "macbinary": True}
        data = bytes(range(256)) * 4096
        resources = bytes(range(255, -1, -1)) * 129
        expected = macbinary(data, resources)
        start = time.monotonic()
        for offset in range(0, len(expected), 32768):
            raw = expected[offset:offset+32768]
            r = await session.call_tool("classic_mac_upload_file", dict(
                args, offset=offset, total=len(expected), data=base64.b64encode(raw).decode()))
            assert not r.isError and r.structuredContent["nextOffset"] == offset + len(raw)
        assert r.structuredContent["eof"]
        middle = time.monotonic()
        for offset in range(0, len(expected), 32768):
            r = await session.call_tool("classic_mac_download_file", dict(args, offset=offset, length=32768))
            assert not r.isError and r.structuredContent["total"] == len(expected)
            raw = base64.b64decode(r.structuredContent["data"], validate=True)
            assert raw == expected[offset:offset+32768]
            assert r.structuredContent["nextOffset"] == offset + len(raw)
        elapsed = time.monotonic() - middle
        assert r.structuredContent["eof"]
        print("PASS", len(expected), "MacBinary bytes, exact data and resource forks,",
              round(len(expected) / 1024 / (middle-start)), "KiB/s up,",
              round(len(expected) / 1024 / elapsed), "KiB/s down")


def transfer():
    asyncio.run(asyncio.wait_for(large_file(), 240))


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with assertions")
    parser = argparse.ArgumentParser(description=__doc__)
    tests = {"off": off, "ping": ping, "guards": guards, "tools": tools, "transfer": transfer, "stop": stop}
    parser.add_argument("test", choices=tests)
    tests[parser.parse_args().test]()
