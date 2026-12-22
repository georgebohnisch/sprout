import assert from 'node:assert/strict';
import {profile} from './pink-profile.mjs';
import {connect,modeOptions} from './pink-client.mjs';

async function main() {
  const [command,address,choice,...rest]=process.argv.slice(2);
  if(command!=='check' || !address || rest.length) throw new Error('Usage: node tools/pink.mjs check PRIVATE_IPV4 | --lab [http | http-bearer | https | https-bearer]');
  const lab=address==='--lab';
  const dir=lab?profile(true):null;
  const ip=lab?'127.0.0.1':address;
  const {mode,endpoint,encrypted}=modeOptions(lab,choice);
  const {client,close}=await connect(dir,ip,lab,mode);
  try {
    assert.equal(client.getServerVersion()?.name,'pink-mcp');
    const {tools}=await client.listTools();
    assert.equal(tools.length,38);
    assert.equal(new Set(tools.map(t=>t.name)).size,38);
    assert.ok(tools.every(t=>!t.name.startsWith("classic_mac_")), "Old tool catalog. Update PinkMCP and reconnect.");
    const resp=await client.callTool({name:'ping',arguments:{target:'local'}});
    assert.ok(!resp.isError && resp.content[0].text==='pong');
    console.log('PASS',mode,encrypted||lab?endpoint.href:'http://'+ip+':19862/mcp','via',ip,'MCP',
      client.getNegotiatedProtocolVersion(),tools.length,'tools, pong');
  } finally {await close();}
}
main().catch(err=>{
  console.error('PinkMCP check failed.',err.code || err.message);
  console.error("Check the mode, token, CA, IP and Start Server.");
  process.exitCode=1;
});
