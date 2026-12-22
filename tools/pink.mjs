import assert from 'node:assert/strict';
import {join} from 'node:path';
import {randomBytes} from 'node:crypto';
import {renameSync,writeFileSync} from 'node:fs';
import {profile,endpoint,readPrivate} from './pink-profile.mjs';
import {connect} from './pink-client.mjs';

const routeHelp='Run node tools/pink.mjs check IP_ADDRESS using the IPv4 address shown after Allow Control.';

async function main() {
  const [command,address,...rest]=process.argv.slice(2);
  if(command==='audit' && !address && !rest.length) {
    const {audit}=await import('./pink-audit.mjs');
    return audit();
  }
  if(command!=='check' || rest.length) throw new Error('Usage: node tools/pink.mjs audit | check [private IPv4 | --lab]');
  const lab=address==='--lab';
  const dir=profile(lab);
  let ip=lab ? '127.0.0.1' : address;
  if(ip===undefined) {
    try {
      ip=readPrivate(dir,'route').toString().trim();
    } catch(err) {
      if(err.code!=='ENOENT') throw err;
    }
    if(!ip) {
      console.error('No IP address saved for Pink Mac yet.');
      console.error(routeHelp);
      process.exitCode=1;
      return;
    }
  }
  const {client,close}=await connect(dir,ip,lab);
  try {
    assert.equal(client.getServerVersion()?.name,'classic-mac-https');
    const {tools}=await client.listTools();
    assert.equal(tools.length,38);
    assert.equal(new Set(tools.map(t=>t.name)).size,38);
    const resp=await client.callTool({name:'classic_mac_ping',arguments:{target:'local'}});
    assert.ok(!resp.isError && resp.content[0].text==='pong');
    if(!lab && address) {
      const tmp=join(dir,'route-'+randomBytes(8).toString('hex'));
      writeFileSync(tmp,ip+'\n',{flag:'wx',mode:0o600});
      renameSync(tmp,join(dir,'route'));
    }
    console.log('PASS',endpoint.href,'via',ip,'TLS 1.3, pinned mutual authentication, MCP',
      client.getNegotiatedProtocolVersion(),tools.length,'tools, pong');
  } finally {await close();}
}
main().catch(err=>{
  console.error('PinkMCP check failed.',err.code || err.message);
  if(process.argv[2]==='check') {
    console.error('Check the local unlock, Allow Control, current IP, and clocks on both Macs.');
    if(process.argv.length===3 && err.code!=='ENOENT')
      console.error('If the address changed, the same certificate still works. '+routeHelp);
  }
  process.exitCode=1;
});
