// Independent, client-only HTTP/1.1 checks. All requests go to the lab on Vega.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import net from 'node:net';
import {setTimeout as pause} from 'node:timers/promises';

const token = readFileSync(new URL('../scratch/native/lab.token', import.meta.url), 'utf8').trim();
assert.match(token, /^[0-9a-f]{64}$/);
const auth = 'Bearer ' + token;
const revision = '2025-11-25';
const host = '127.0.0.1';
const port = 19861;
const rpc = (method, params={}, id=1) => ({jsonrpc:'2.0', id, method, params});
const ping = rpc('ping');
const init = rpc('initialize', {
  clientInfo: {name:'native-wire-check',version:'1.0.0'},
  protocolVersion:revision, capabilities:{}
});
const call = name => rpc('tools/call', {name, arguments:{}});
let passed = 0;

async function exchange(body, overrides={}, options={}) {
  const content = Buffer.from(typeof body === 'string' ? body : JSON.stringify(body));
  const headers = {
    Host: host + ':' + port,
    Authorization: auth,
    Accept: 'application/json, text/event-stream',
    'Content-Type':'application/json',
    'MCP-Protocol-Version': revision,
    'Content-Length': content.length,
    Connection: 'close',
    ...overrides,
  };
  const head = [options.line ?? 'POST /mcp HTTP/1.1'];
  for (const [key, value] of Object.entries(headers)) {
    if (value !== null) head.push(key + ': ' + value);
  }
  const prefix = Buffer.from(head.join('\r\n') + '\r\n\r\n');
  const socket = net.createConnection({host,port});
  socket.setTimeout(6500, () => socket.destroy(new Error('No HTTP response')));
  const response = [];
  try {
    if (options.split) {
      socket.write(prefix.subarray(0, prefix.length-1));
      await pause(75);
      socket.write(Buffer.concat([prefix.subarray(-1), content.subarray(0,5)]));
      await pause(75);
      socket.write(content.subarray(5));
    } else {
      socket.write(Buffer.concat([prefix,content]));
    }
    for await (const chunk of socket) response.push(chunk);
  } finally {
    socket.destroy();
  }
  const raw = Buffer.concat(response).toString('utf8');
  if (raw.includes(token)) throw new Error('Lab ticket reflected in a response');
  const end = raw.indexOf('\r\n\r\n');
  assert.ok(end > 0, 'Missing HTTP response');
  const fields = raw.slice(0,end);
  const result = raw.slice(end+4);
  const status = Number(/^HTTP\/1\.1 ([0-9]{3}) /.exec(fields)?.[1]);
  assert.equal(Number(/Content-Length: (\d+)/i.exec(fields)?.[1]), Buffer.byteLength(result));
  assert.match(fields, /Connection: close/i);
  if (result) assert.match(fields, /Content-Type: application\/json/i);
  return {status, fields, data:result && JSON.parse(result)};
}

async function check(label, status, body, headers, options, code) {
  const r = await exchange(body, headers, options);
  assert.equal(r.status, status, label);
  if (code) assert.equal(r.data?.error?.code,code,label);
  else if (status === 200) {
    assert.equal(r.data.jsonrpc,'2.0');
    assert.equal(r.data.id,body.id);
    assert.ok(r.data.result);
  } else assert.equal(r.data,'',label);
  console.log('PASS', label, status, code ?? '');
  ++passed;
  return r;
}

const hello = await check('initialize',200,init,{'MCP-Protocol-Version':null});
assert.equal(hello.data.result.protocolVersion, revision);
await check('initialized',202,{jsonrpc:'2.0',method:'notifications/initialized'});
const listing = await check('tool discovery',200,rpc('tools/list'));
assert.deepEqual(listing.data.result.tools.map(t=>t.name), ['classic_mac_ping','classic_mac_get_about']);
const pong = await check('split headers and body, escaped ID',200,
  rpc('tools/call', {name:'classic_mac_ping'}, 'id "雪"\\\n'), {}, {split:true});
assert.equal(pong.data.result.content[0].text,'pong');
const about = await check('OS version and RAM',200,call('classic_mac_get_about'));
assert.equal(about.data.result.structuredContent.ramKiB, 98304);
console.log(about.data.result.content[0].text);
const blocked = await check('missing ticket',401,init,{Authorization:null});
assert.match(blocked.fields,/WWW-Authenticate: Bearer/);
await check('wrong ticket',401,ping,{Authorization:'Bearer '+'0'.repeat(64)});
await check('browser origin',403,ping,{Origin:'https://invalid.example'});
await check('unexpected authority',403,ping,{Host:'invalid.example'});
await check('route',404,ping,{},{line:'POST /other HTTP/1.1'});
const get = await check('no standalone SSE',405,'',{}, {line:'GET /mcp HTTP/1.1'});
assert.match(get.fields,/Allow: POST/);
await check('stateless server',405,'',{}, {line:'DELETE /mcp HTTP/1.1'});
await check('missing length',411,ping,{'Content-Length':null});
await check('body bound',413,ping,{'Content-Length':4097});
await check('header bound',431,'',{'X-Comment':'a'.repeat(3900)});
await check('ambiguous framing',400,ping,{'content-length':1});
await check('unsupported encoding',400,ping,{'Transfer-Encoding':'chunked'});
await check('wrong response types',406,ping,{Accept:'text/plain'});
await check('wrong media type',415,ping,{'Content-Type':'text/plain'});
await check('unknown version',400,ping,{'MCP-Protocol-Version':'2099-01-01'});
await check('missing version',400,ping,{'MCP-Protocol-Version':null});
await check('invalid JSON',400,'{',{}, {},-32700);
await check('batch rejected',400,[ping],{}, {},-32600);
await check('duplicate method',400,'{"jsonrpc":"2.0","id":1,"method":"ping","me\\u0074hod":"ping"}',{}, {},-32600);
await check('unknown method',200,rpc('unavailable'),{}, {},-32601);
await check('absent control tool',200,call('classic_mac_click'),{}, {},-32602);
await check('undeclared arguments',200,rpc('tools/call',{name:'classic_mac_ping',arguments:{x:1}}),{}, {},-32602);
await check('incomplete body times out',408,'{',{'Content-Length':20});
await check('healthy after rejections',200,ping);

// The current revision moves version negotiation and routing into every POST.
const current = '2026-07-28';
const modern = (method, params={}, version=current) => rpc(method, {
  ...params, _meta:{
    'io.modelcontextprotocol/protocolVersion':version,
    'io.modelcontextprotocol/clientCapabilities':{},
  },
});
const headers = method => ({'MCP-Protocol-Version':current,'Mcp-Method':method});
const request = modern('tools/call',{name:'classic_mac_ping', arguments:{}});
const routing = {...headers('tools/call'), 'Mcp-Name':'classic_mac_ping'};
const discovery = await check('current discovery', 200, modern('server/discover'), headers('server/discover'));
assert.deepEqual(discovery.data.result.supportedVersions,[current, revision]);
assert.equal(discovery.data.result.resultType,'complete');
const currentList = await check('current catalog',200, modern('tools/list'), headers('tools/list'));
for (const r of [discovery, currentList]) {
  assert.equal(r.data.result.ttlMs, 0);
  assert.equal(r.data.result.cacheScope,'private');
}
const encoded = '=?base64?' + Buffer.from('classic_mac_ping').toString('base64') + '?=';
const direct = await check('encoded name',200,request,{...routing,'Mcp-Name':encoded});
assert.equal(direct.data.result.content[0].text,'pong');
await check('missing method',400,request,{...routing,'Mcp-Method':null},{},-32020);
await check('method mismatch',400,request,{...routing,'Mcp-Method':'ping'},{},-32020);
await check('missing name',400,request,headers('tools/call'),{},-32020);
await check('name mismatch',400,request,{...routing,'Mcp-Name':'classic_mac_get_about'},{},-32020);
await check('version mismatch',400,request,{...routing,'MCP-Protocol-Version':revision},{},-32020);
await check('missing metadata',400,ping,headers('ping'),{},-32602);
const bad = '2099-01-01';
const unsupported = await check('version negotiation',400,modern('ping',{},bad),
  {...headers('ping'),'MCP-Protocol-Version':bad},{},-32022);
assert.deepEqual(unsupported.data.error.data.supported,[current, revision]);
await check('legacy still works',200,ping);
console.log(passed, 'native HTTP checks passed');

// Exercise both wire revisions with a valid lab ticket. The full tool catalog
// is never linked into this server and a ticket confers no control capability.
if (process.argv.includes('--kit')) {
  const original = readFileSync(new URL('../classic_mcp/server.py', import.meta.url), 'utf8');
  const names = [...original.matchAll(/@tool\("([a-z_]+)"/g)].map(m=>'classic_mac_'+m[1]);
  assert.equal(new Set(names).size, 30);
  const enabled = ['classic_mac_ping','classic_mac_get_about'];
  assert.deepEqual(currentList.data.result.tools.map(t=>t.name),enabled);
  const privateTools = names.filter(name=>!enabled.includes(name));
  privateTools.push(...['wait_for_window','wait_for_dialog','get_window_controls','search_files',
    'move_file','rename_file','copy_file','get_system_info'].map(name => 'classic_mac_'+name));
  assert.equal(new Set(privateTools).size, 36);
  for (const name of privateTools) {
    const arg = {name, arguments:{}};
    await check('denied '+name,200,rpc('tools/call',arg),{}, {},-32602);
    await check('modern denied '+name,200,modern('tools/call',arg),{...routing,'Mcp-Name':name}, {},-32602);
  }
  await check('no authorization via JSON',200,rpc('tools/call',{
    name:'classic_mac_heartbeat',arguments:{secure:true,localConsent:true}
  }),{}, {},-32602);
  await check('healthy after full catalog checks',200,ping);
  console.log('PASS all 36 private tool names refused on both HTTP revisions,',passed,'checks total');
}
