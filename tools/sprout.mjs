import assert from 'node:assert/strict';
import {appVersion,checkCatalog} from './classic-release.mjs';
import {labProfile,port} from './classic-profile.mjs';
import {connect,modeOptions} from './classic-client.mjs';

async function main() {
  const [command,address,choice,...rest]=process.argv.slice(2);
  if(command!=='check' || !address || rest.length) throw new Error('Usage: node tools/sprout.mjs check PRIVATE_IPV4 | --lab [http | http-bearer | https | https-bearer]');
  const lab=address==='--lab';
  const dir=lab?labProfile():null;
  const ip=lab?'127.0.0.1':address;
  const {mode,endpoint,encrypted}=modeOptions(lab,choice);
  const {client,close}=await connect(dir,ip,lab,mode);
  try {
    const info=client.getServerVersion();
    // The diagnostic client can also identify a Mac awaiting the rename.
    const legacy=!lab && info?.version!==appVersion && info?.name==='ClassicMCP';
    assert.equal(info?.name,legacy?'ClassicMCP':'Sprout');
    assert.equal(info.title,legacy?'Classic MCP':'Sprout');
    if(lab)assert.equal(info.version,appVersion);
    console.log('PASS serverInfo',info.name,info.title,info.version);
    const {tools}=await client.listTools();
    checkCatalog(tools,info.version);
    const resp=await client.callTool({name:'ping',arguments:{}});
    assert.ok(!resp.isError && resp.content[0].text==='pong');
    console.log('PASS',mode,encrypted||lab?endpoint.href:'http://'+ip+':'+port+'/mcp','via',ip,'MCP',
      client.getNegotiatedProtocolVersion(),tools.length,'tools, pong');
  } finally {await close();}
}
main().catch(err=>{
  console.error('Sprout check failed.',err.code || err.message);
  console.error("Check the mode, token, CA, IP and Start Server.");
  process.exitCode=1;
});
