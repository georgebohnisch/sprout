// Official MCP client with a private, per-process mTLS fetch implementation.
// No redirects, proxy, environment CA changes, or bridge.
import assert from 'node:assert/strict';
import {existsSync,readFileSync,statSync} from 'node:fs';
import {Agent, request} from 'node:https';
import {createRequire} from 'node:module';

const require = createRequire(new URL('../scratch/sdk/package.json', import.meta.url));
const {Client, StreamableHTTPClientTransport} = require('@modelcontextprotocol/client');
const endpoint = new URL('https://127.0.0.1:19862/mcp');
const live = new URL('../scratch/secure/live', import.meta.url);
const run = readFileSync(live,'utf8').trim();
assert.match(run,/^run-[a-zA-Z0-9]{8}$/);
const dir = new URL(run+'/', live);
assert.equal(statSync(dir).mode & 0o077,0);
assert.ok(!existsSync(new URL('private.iso',dir)));
const read = file => readFileSync(new URL(file,dir));
const identity = {
  ca:read('ca.crt'), cert:read('client.crt'), key:read('client.key'),
  rejectUnauthorized:true, minVersion:'TLSv1.3', ALPNProtocols:['http/1.1'],
};
const reuse = process.argv.includes('--reuse');
const agent = reuse ? new Agent({keepAlive:true, maxSockets:1, maxCachedSessions:0}) : false;
let connections = 0;
const seen = [];
const transport = new StreamableHTTPClientTransport(endpoint, {
  fetch: async (url, options) => {
    const req = new Request(url,options);
    assert.equal(req.url,endpoint.href);
    assert.equal(req.method,'POST');
    assert.equal(req.headers.get('mcp-protocol-version'),'2026-07-28');
    const body = Buffer.from(await req.arrayBuffer());
    const headers = Object.fromEntries(req.headers);
    headers.connection = reuse ? 'keep-alive' : 'close';
    headers['content-length'] = String(body.length);
    return new Promise((resolve,reject)=>{
      const q = request(endpoint,{
        ...identity, method:req.method, headers, agent,
        signal:AbortSignal.any([req.signal,AbortSignal.timeout(15000)]),
      }, res => {
        const chunks = [];
        res.on('error', reject);
        res.on('data', data=>chunks.push(data));
        res.on('end', ()=>{
          if(!res.complete || res.statusCode !== 200) {
            reject(new Error('Incomplete reply or HTTP '+res.statusCode));
            return;
          }
          seen.push(headers['mcp-method']);
          resolve(new Response(Buffer.concat(chunks),{status:200,headers:res.headers}));
        });
      });
      q.on('socket',s => { if(s.connecting) ++connections; });
      q.on('error',reject);
      q.end(body);
    });
  },
});
const client = new Client({name:'secure-ppc-check',version:'1.0.0'}, {
  versionNegotiation: {mode:'auto',probe:{timeoutMs:10000}},
});
try {
  await client.connect(transport);
  assert.equal(client.getProtocolEra(),'modern');
  assert.equal(client.getNegotiatedProtocolVersion(),'2026-07-28');
  assert.equal(client.getServerVersion()?.name,'classic-mac-https');
  const {tools} = await client.listTools();
  assert.equal(new Set(tools.map(t=>t.name)).size,38);
  assert.equal(tools.length,38);
  const call = async (name, args={})=>{
    const reply = await client.callTool({name:'classic_mac_'+name,arguments:args});
    assert.ok(!reply.isError);
    return reply.content[0].text;
  };
  assert.equal(await call('ping',{target:'local'}),'pong');
  assert.equal(await call('list_targets'),'local: pong');
  assert.match(await call('get_about'),/Mac OS 9\.2\.1.*98304 KiB/);
  assert.deepEqual(seen,['server/discover','tools/list','tools/call','tools/call','tools/call']);
  console.log('PASS TypeScript SDK 2026-07-28 discovery, 38 tools, ping, targets, OS 9.2.1');
  if(process.argv.includes('--soak')){
    const times=[],free=[];
    for(let i=0;i<100;i++){
      const start=performance.now();
      const about=await call('get_about');
      times.push(performance.now()-start);
      free.push(Number(about.match(/free heap (\d+) KiB/)[1]));
    }
    times.sort((a,b)=>a-b);
    assert.equal(connections, reuse ? 7 : 105);
    console.log('PASS',connections,'TLS connections including discovery, 100 timed calls, median',((times[49]+times[50])/2).toFixed(1),
      'ms, p95',times[94].toFixed(1),'ms, reported free heap KiB',Math.min(...free),'to',Math.max(...free));
  }
} finally {
  await client.close();
  if (agent) agent.destroy();
}
