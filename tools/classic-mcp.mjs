import assert from 'node:assert/strict';
import {profile,port} from './classic-profile.mjs';
import {connect,modeOptions} from './classic-client.mjs';

async function main() {
  const [command,address,choice,...rest]=process.argv.slice(2);
  if(command!=='check' || !address || rest.length) throw new Error('Usage: node tools/classic-mcp.mjs check PRIVATE_IPV4 | --lab [http | http-bearer | https | https-bearer]');
  const lab=address==='--lab';
  const dir=lab?profile(true):null;
  const ip=lab?'127.0.0.1':address;
  const {mode,endpoint,encrypted}=modeOptions(lab,choice);
  const {client,close}=await connect(dir,ip,lab,mode);
  try {
    const info=client.getServerVersion();
    assert.equal(info?.name,'ClassicMCP');
    assert.equal(info.title,'Classic MCP');
    if(lab)assert.equal(info.version,'0.4.9');
    console.log('PASS serverInfo',info.name,info.title,info.version);
    const {tools}=await client.listTools();
    // A connectivity check should still work before updating the app on disk.
    const expected=['0.4.2','0.4.3'].includes(info.version)?38:info.version==='0.4.4'?39:info.version==='0.4.5'?40:info.version==='0.4.6'?42:info.version==='0.4.7'?46:info.version==='0.4.8'?58:57;
    assert.equal(tools.length,expected);
    assert.equal(new Set(tools.map(t=>t.name)).size,expected);
    assert.ok(tools.every(t=>!t.name.startsWith("classic_mac_")), "Old tool catalog. Update Classic MCP and reconnect.");
    const resp=await client.callTool({name:'ping',arguments:{}});
    assert.ok(!resp.isError && resp.content[0].text==='pong');
    console.log('PASS',mode,encrypted||lab?endpoint.href:'http://'+ip+':'+port+'/mcp','via',ip,'MCP',
      client.getNegotiatedProtocolVersion(),tools.length,'tools, pong');
  } finally {await close();}
}
main().catch(err=>{
  console.error('Classic MCP check failed.',err.code || err.message);
  console.error("Check the mode, token, CA, IP and Start Server.");
  process.exitCode=1;
});
