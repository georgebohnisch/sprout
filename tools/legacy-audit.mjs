// Historical mutual TLS build only (9b98bb4). Current Classic MCP does not use this enrollment.
// Offline preflight. Do not include key or enrollment contents in diagnostics.
import {createDecipheriv,createHash,createPrivateKey,X509Certificate} from 'node:crypto';
import {existsSync} from 'node:fs';
import {join} from 'node:path';
import {profile,readPrivate,hostname} from './classic-profile.mjs';

export function audit() {
  const dir=profile(false);
  const read=file=>readPrivate(dir,file);
  function check(ok){if(!ok)throw new Error('Pink Mac enrollment did not pass offline verification');}
  check(read('enrollment').toString()==='Pink Mac\n');
  for (const name of ['ca.key','server.key','other.key','other.crt']) check(!existsSync(join(dir,name)));
  const blob=read('MCP Identity');
  check(blob.length>65536 && blob.length<=70*1024 && blob.subarray(0,8).toString()==='PINKMCP1');
  // A separately restored original can coexist with an edited TextEdit copy.
  // Always authenticate the selected file, with no guessing or retry.
  const recovered='Verified Unlock Code.txt';
  const filename=existsSync(join(dir,recovered)) ? recovered : 'Unlock Code.txt';
  const code=read(filename);
  check(/^(?:[A-F0-9]{4} ){7}[A-F0-9]{4}\n$/.test(code.toString()));
  const raw=Buffer.from(code.toString().replace(/\s/g,''),'hex');
  code.fill(0);
  const digest=createHash('blake2b512').update(raw).digest();
  raw.fill(0);
  const open=createDecipheriv('chacha20-poly1305',digest.subarray(0,32),blob.subarray(8,20),
    {authTagLength:16});
  digest.fill(0);
  open.setAAD(blob.subarray(0,8));
  open.setAuthTag(blob.subarray(20,36));
  const plain=open.update(blob.subarray(36));
  try {
    check(open.final().length===0);
    let at=40;
    function field() {
      const n=plain.readUInt16BE(at);
      at+=2;
      check(n>0 && n<=1024 && at+n<=plain.length-65536);
      at+=n;
      return plain.subarray(at-n,at);
    }
    const [ca,server,client]=['ca','server','client'].map(name=>{
      const cert=new X509Certificate(read(name+'.crt'));
      check(cert.raw.equals(field()));
      check(Date.parse(cert.validFrom)<=Date.now() && Date.now()<Date.parse(cert.validTo));
      return cert;
    });
    check(ca.ca && !server.ca && !client.ca && server.verify(ca.publicKey) && client.verify(ca.publicKey));
    check(server.subjectAltName==='DNS:'+hostname && server.checkHost(hostname)===hostname);
    check(server.keyUsage?.includes('1.3.6.1.5.5.7.3.1') && client.keyUsage?.includes('1.3.6.1.5.5.7.3.2'));
    check(server.checkPrivateKey(createPrivateKey({key:field(),type:'sec1',format:'der'})));
    const clientPem=read('client.key');
    try {check(client.checkPrivateKey(createPrivateKey(clientPem)));}finally{clientPem.fill(0);}
    check(plain.length-at===256*256);
    if(filename===recovered)console.log('Using Verified Unlock Code.txt. The edited Unlock Code.txt is not in use.');
    console.log('Verified private profile, envelope, CA, both keys, usage and DNS name. Expires',server.validTo);
  } finally {plain.fill(0);}
}
