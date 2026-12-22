// Only against the throwaway profile of the local, restricted QEMU guest.
import assert from 'node:assert/strict';
import {request} from 'node:https';
import {X509Certificate} from 'node:crypto';
import {endpoint,profile,readPrivate,hostname} from './pink-profile.mjs';
import {identity,route,connect} from './pink-client.mjs';

const dir=profile(true);
const tls=identity(dir,'127.0.0.1',true);
const probe=(options={},host=endpoint.host)=>new Promise((resolve,reject)=>{
  const q=request(endpoint,{...tls,...options,agent:false,headers:{host,connection:'close'},
    signal:AbortSignal.timeout(5000)},res=>{
    res.resume();
    res.once('end',()=>resolve(res.statusCode));
    res.on('error',reject);
  });
  q.on('error',reject);
  q.end();
});
const blocked=err=>/ECONNRESET|EPROTO|ERR_SSL_/.test(err.code);
if (process.argv[2]==='closed') {
  await assert.rejects(probe(),blocked);
  console.log('PASS no TLS response before consent or after quit');
} else {
  assert.equal(process.argv[2],'live');
  assert.equal(await probe(),405);
  await assert.rejects(probe({cert:undefined,key:undefined}),blocked);
  await assert.rejects(probe({cert:readPrivate(dir,'other.crt'),key:readPrivate(dir,'other.key')}),blocked);
  assert.equal(await probe({},'127.0.0.1:19862'),403);
  const server=new X509Certificate(readPrivate(dir,'server.crt'));
  assert.equal(server.subjectAltName,'DNS:'+hostname);
  assert.equal(tls.checkServerIdentity(hostname,server.toLegacyObject()),undefined);
  assert.ok(tls.checkServerIdentity('other.home.arpa',server.toLegacyObject()));
  const changed=server.toLegacyObject();
  changed.raw=readPrivate(dir,'other.crt');
  assert.match(tls.checkServerIdentity(hostname,changed).message,/Unrecognized/);
  for(const ip of ['192.168.86.39','192.168.86.225','10.0.3.15','172.31.255.2']) {
    // Inspect only the client-local resolver. No LAN connection.
    route(ip)(hostname,{all:true},(err,list)=>{assert.ifError(err);assert.equal(list[0].address,ip);});
    assert.equal(tls.checkServerIdentity(hostname,server.toLegacyObject()),undefined);
    assert.throws(()=>route(ip,true));
  }
  for(const ip of ['127.0.0.1','172.32.0.1','169.254.1.1','8.8.8.8','::1','host','10.0.1.1:80'])
    assert.throws(()=>route(ip));
  const {client,close}=await connect(dir,'127.0.0.1',true);
  try {
    const resp=await client.callTool({name:'classic_mac_get_about',arguments:{}});
    assert.ok(!resp.isError && /Mac OS 9\.2\.1/.test(resp.content[0].text));
  } finally {await close();}
  console.log('PASS missing client, alternate signed client, wrong authority, pin, route policy, guest about');
}
