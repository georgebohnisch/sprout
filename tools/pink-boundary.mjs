// Uses only the loopback forward and throwaway credentials of a running QEMU lab.
import assert from 'node:assert/strict';
import {Agent, request} from 'node:https';
import {request as plaintext} from 'node:http';
import {X509Certificate} from 'node:crypto';
import {setTimeout as pause} from 'node:timers/promises';
import {endpoint,profile,readPrivate,hostname} from './pink-profile.mjs';
import {identity,route,bearer,connect} from './pink-client.mjs';

const dir=profile(true);
const probe=(options={},headers={},body='{}',agent=false)=>new Promise((resolve,reject)=>{
  const q=request(endpoint,{lookup:route('127.0.0.1',true),family:4,servername:hostname,
    minVersion:'TLSv1.3',rejectUnauthorized:true,...options,method:'POST',agent,
    headers:{host:endpoint.host,connection:agent?'keep-alive':'close',accept:'application/json, text/event-stream',
      'content-type':'application/json','mcp-protocol-version':'2025-11-25','content-length':Buffer.byteLength(body),...headers},
    signal:AbortSignal.timeout(8000)},res=>{
    res.resume();
    res.once('end',()=>resolve([res.statusCode,q.reusedSocket,res.headers]));
    res.on('error',reject);
  });
  q.on('error',reject);
  q.end(body);
});
const blocked=err=>/ECONNRESET|ECONNREFUSED|EPROTO|ERR_SSL_/.test(err.code);
if(process.argv[2]==='closed'){
  await assert.rejects(probe(),blocked);
  console.log('PASS no TLS response before consent or after stop');
}else{
  assert.equal(process.argv[2],'live');
  const tls=identity(dir,'127.0.0.1',true);
  const authorization=bearer(dir,true);
  const ping='{"jsonrpc":"2.0","id":4,"method":"ping"}';
  const list='{"jsonrpc":"2.0","id":3,"method":"tools/list"}';
  const sensitive='{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"classic_mac_screenshot"}}';
  await assert.rejects(probe(),err=>/SELF_SIGNED|UNABLE_TO_VERIFY|UNABLE_TO_GET_ISSUER/.test(err.code));
  await assert.rejects(probe({...tls,servername:'different.home.arpa'}),{code:'ERR_TLS_CERT_ALTNAME_INVALID'});
  await assert.rejects(new Promise((resolve,reject)=>{
    const q=plaintext({hostname:'127.0.0.1',port:19862,path:'/mcp',method:'POST',
      headers:{host:endpoint.host},signal:AbortSignal.timeout(7500)},res=>{res.resume();resolve(res.statusCode);});
    q.on('error',reject);q.end(list);
  }),err=>blocked(err)||err.code==='HPE_INVALID_CONSTANT');
  console.log('PASS untrusted CA, wrong server name and plaintext rejected');
  const status=async (expected,headers={},body=list)=>assert.equal((await probe(tls,headers,body))[0],expected);
  await status(403,{host:'outside.invalid:19862',authorization});
  await status(403,{origin:'null',authorization});
  await status(400,{authorization:[authorization,authorization]});
  await status(401,{},sensitive);
  await status(401,{authorization:'Bearer '+'0'.repeat(32)});
  await status(401,{authorization:'Bearer  '+authorization.slice(7)});
  await status(401,{authorization:'Basic invalid'});
  const [code,,headers]=await probe(tls,{},list);
  assert.equal(code,401);
  assert.match(headers['www-authenticate'],/^Bearer /);
  await status(429,{authorization});
  await pause(3300);
  const agent=new Agent({keepAlive:true,maxSockets:1,maxCachedSessions:0});
  try{
    assert.equal((await probe(tls,{authorization},ping,agent))[0],200);
    const [denied,reused]=await probe(tls,{},list,agent);
    assert.equal(reused,true);assert.equal(denied,401);
  }finally{agent.destroy();}
  console.log('PASS Host, Origin, duplicate, missing and wrong token, sensitive call, throttling and same-socket reauthorization');
  for(const ip of ['192.168.1.225','10.0.3.15','172.31.255.2']){
    route(ip)(hostname,{all:true},(err,list)=>{assert.ifError(err);assert.equal(list[0].address,ip);});
    assert.throws(()=>route(ip,true));
  }
  for(const ip of ['127.0.0.1','172.32.0.1','169.254.1.1','8.8.8.8','::1','host','10.0.1.1:80'])
    assert.throws(()=>route(ip));
  const {client,close}=await connect(dir,'127.0.0.1',true);
  try{
    const call=async(name,args={})=>client.callTool({name:'classic_mac_'+name,arguments:args});
    const resp=await call('get_about');
    assert.ok(!resp.isError && /Mac OS 9\.2\.1/.test(resp.content[0].text));
    const pem=await call('read_text',{path:'Untitled:Desktop Folder:PinkMCP.pem'});
    assert.ok(!pem.isError);
    const text=pem.content[0].text.replace(/\r\n?/g,'\n');
    assert.ok(!text.includes('PRIVATE'));
    assert.deepEqual(new X509Certificate(text).raw,new X509Certificate(readPrivate(dir,'ca.crt')).raw);
  }finally{await close();}
  console.log('PASS routes, authenticated about, exported Desktop public CA matches inspected TLS root');
}
