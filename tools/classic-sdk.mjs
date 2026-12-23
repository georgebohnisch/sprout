// Stock MCP SDK fetch, certificate verification and requestInit headers.
// Only the test process's DNS resolver is replaced. Never reach the LAN.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createRequire, syncBuiltinESMExports} from 'node:module';
import dns from 'node:dns';
import {profile} from './classic-profile.mjs';
import {bearer,route,modeOptions} from './classic-client.mjs';
const dir=profile(true);
const {endpoint,encrypted,token,mode}=modeOptions(true);
if(encrypted) assert.equal(process.env.NODE_EXTRA_CA_CERTS,dir+'/ca.crt');
dns.lookup=route('127.0.0.1',true);
syncBuiltinESMExports();
const require=createRequire(new URL('../scratch/sdk/package.json',import.meta.url));
const {Client,StreamableHTTPClientTransport}=require('@modelcontextprotocol/client');
const client=new Client({name:'classic-mcp-sdk',version:'1.0.0'},
  {versionNegotiation:{mode:'auto',probe:{timeoutMs:10000}}});
const transport=new StreamableHTTPClientTransport(endpoint,{
  requestInit:{headers:token?{Authorization:bearer(dir,true)}:{},redirect:'error'}
});
try{
  await client.connect(transport);
  const info=client.getServerVersion();
  assert.equal(info?.name,'ClassicMCP');
  assert.equal(info.title,'Classic MCP');
  assert.equal(info.version,'0.4.3');
  const {tools}=await client.listTools();
  assert.equal(tools.length,38);
  assert.equal(new Set(tools.map(t=>t.name)).size,38);
  assert.ok(tools.every(t=>!t.name.startsWith('classic_mac_')));
  const readme=readFileSync(new URL('../README.md',import.meta.url),'utf8');
  const catalog=[...readme.matchAll(/^\| `([a-z_]+)` \|/gm)].map(row=>row[1]);
  assert.deepEqual(catalog.sort(),tools.map(t=>t.name).sort(),'README vs tools/list');
  const response=await client.callTool({name:'ping',arguments:{}});
  assert.equal(response.content[0].text,'pong');
  console.log('PASS',mode,'stock SDK transport, no client certificate, README matches 38 tools and pong');
}finally{await client.close();}
