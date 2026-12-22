import assert from 'node:assert/strict';
import {profile,endpoint} from './pink-profile.mjs';
import {connect} from './pink-client.mjs';

async function main() {
  const [command,address,...rest]=process.argv.slice(2);
  if(command!=='check' || !address || rest.length) throw new Error('Usage: node tools/pink.mjs check PRIVATE_IPV4 | --lab');
  const lab=address==='--lab';
  const dir=lab?profile(true):null;
  const ip=lab?'127.0.0.1':address;
  const {client,close}=await connect(dir,ip,lab);
  try {
    assert.equal(client.getServerVersion()?.name,'classic-mac-https');
    const {tools}=await client.listTools();
    assert.equal(tools.length,38);
    assert.equal(new Set(tools.map(t=>t.name)).size,38);
    const resp=await client.callTool({name:'classic_mac_ping',arguments:{target:'local'}});
    assert.ok(!resp.isError && resp.content[0].text==='pong');
    console.log('PASS',endpoint.href,'via',ip,'TLS 1.3, verified server and bearer, MCP',
      client.getNegotiatedProtocolVersion(),tools.length,'tools, pong');
  } finally {await close();}
}
main().catch(err=>{
  console.error('PinkMCP check failed.',err.code || err.message);
  console.error("Check the public CA, token, IP, clocks and Allow Control.");
  process.exitCode=1;
});
