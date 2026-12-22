import assert from 'node:assert/strict';
import {join} from 'node:path';
import {randomBytes} from 'node:crypto';
import {renameSync,writeFileSync} from 'node:fs';
import {profile,endpoint,readPrivate} from './pink-profile.mjs';
import {connect} from './pink-client.mjs';

async function main() {
  const [command,address,...rest]=process.argv.slice(2);
  if(command==='audit' && !address && !rest.length) {
    const {audit}=await import('./pink-audit.mjs');
    return audit();
  }
  if(command!=='check' || rest.length) throw new Error('Usage: node tools/pink.mjs audit | check [private IPv4 | --lab]');
  const lab=address==='--lab';
  const dir=profile(lab);
  const ip=lab ? '127.0.0.1' : address || readPrivate(dir,'route').toString().trim();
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
  console.error('Check the local unlock, Allow Control, current IP, and clocks on both Macs.');
  process.exitCode=1;
});
