// Current MCP SDK client. No subprocess, bridge, global settings or paired files.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createRequire} from 'node:module';

const require = createRequire(new URL('../scratch/sdk/package.json', import.meta.url));
const {Client, StreamableHTTPClientTransport} = require('@modelcontextprotocol/client');
const endpoint = new URL('http://127.0.0.1:19861/mcp');
const ticket = readFileSync(new URL('../scratch/native/lab.token', import.meta.url), 'utf8').trim();
assert.match(ticket, /^[0-9a-f]{64}$/);
const seen = [];
let measuring = false;
const transport = new StreamableHTTPClientTransport(endpoint, {
  requestInit: {headers: {Authorization: 'Bearer ' + ticket}},
  fetch: async (url, options) => {
    const req = new Request(url, options);
    assert.equal(req.url, endpoint.href);
    const response = await fetch(req, {redirect:'error', signal: AbortSignal.any([
      req.signal, AbortSignal.timeout(10000),
    ])});
    const method = req.headers.get('mcp-method');
    const revision = req.headers.get('mcp-protocol-version');
    if (!measuring) console.log(method, revision, 'HTTP', response.status);
    assert.equal(revision,'2026-07-28');
    assert.equal(response.status,200);
    seen.push(method);
    return response;
  },
});
const client = new Client({name:'native-check',version:'1.0.0'}, {
  versionNegotiation: {mode:'auto',probe:{timeoutMs:7000}},
});
try {
  await client.connect(transport);
  assert.equal(client.getProtocolEra(), 'modern', 'No fallback to legacy allowed in this check');
  assert.equal(client.getNegotiatedProtocolVersion(), '2026-07-28');
  assert.equal(client.getServerVersion()?.name, 'native-os9-lab');
  assert.equal(seen[0], 'server/discover');
  const listing = await client.listTools();
  assert.deepEqual(listing.tools.map(tool=>tool.name), ['classic_mac_ping','classic_mac_get_about']);
  for (const tool of listing.tools) {
    const reply = await client.callTool({name:tool.name, arguments:{}});
    assert.ok(!reply.isError);
    console.log(tool.name, reply.content[0].text);
    if (tool.name === 'classic_mac_ping') assert.equal(reply.content[0].text, 'pong');
    else {
      assert.equal(reply.structuredContent.os, '9.2.1');
      assert.equal(reply.structuredContent.ramKiB, 98304);
      assert.ok(reply.structuredContent.ticks > 0);
    }
  }
  assert.deepEqual(seen,['server/discover','tools/list','tools/call','tools/call']);
  console.log('PASS modern SDK discovery and read-only calls');
  if (process.argv.includes('--soak')) {
    measuring = true;
    const times = [], ticks = [];
    for (let i = 0; i < 100; ++i) {
      const start = performance.now();
      const reply = await client.callTool({name:'classic_mac_get_about', arguments:{}});
      times.push(performance.now() - start);
      assert.ok(!reply.isError);
      assert.equal(reply.structuredContent.os, '9.2.1');
      assert.equal(reply.structuredContent.ramKiB, 98304);
      ticks.push(reply.structuredContent.ticks);
    }
    assert.equal(seen.length,104);
    assert.ok(seen.slice(4).every(m => m === 'tools/call'));
    assert.ok(ticks.at(-1) > ticks[0]);
    times.sort((a,b) => a-b);
    console.log('PASS 100 sequential about calls, guest ticks', ticks[0], 'to', ticks.at(-1),
      'median', ((times[49]+times[50])/2).toFixed(1), 'ms, p95', times[94].toFixed(1), 'ms');
  }
} finally {
  await client.close();
}
