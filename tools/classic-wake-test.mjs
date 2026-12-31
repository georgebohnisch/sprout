// Use the restricted QEMU suite with the guest stopped at the Finder desktop.
// Time a single MCP ping without SDK setup, TLS or unrelated monitor traffic.
import assert from 'node:assert/strict';
import http from 'node:http';
import {setTimeout as pause} from 'node:timers/promises';
import {labProfile} from './classic-profile.mjs';

labProfile();
assert.equal(process.env.CLASSIC_MCP_LAB_MODE,'http');
const body=JSON.stringify({jsonrpc:'2.0',id:1,method:'tools/call',params:{name:'ping',arguments:{}}});
function sample(agent,reuse) {
  const start=performance.now();
  return new Promise((resolve,reject)=>{
    const req=http.request({hostname:'127.0.0.1',port:19862,method:'POST',path:'/mcp',agent,
      headers:{host:'10.0.2.15:19862','mcp-protocol-version':'2025-11-25',
        accept:'application/json, text/event-stream','content-type':'application/json',
        'content-length':Buffer.byteLength(body)},signal:AbortSignal.timeout(6000)},res=>{
      let text='';
      res.setEncoding('utf8').on('data',s=>text+=s).on('error',reject);
      res.on('end',()=>{
        const elapsed=performance.now()-start;
        try {
          assert.equal(req.reusedSocket,reuse);
          assert.equal(res.statusCode,200);
          assert.equal(JSON.parse(text).result.content[0].text,'pong');
          resolve(elapsed);
        } catch(error){reject(error);}
      });
    });
    req.on('error',reject);
    req.end(body);
  });
}
const fresh=[],idle=[];
// Cross the 90-tick quiet threshold. Vary phase relative to 60 Hz ticks.
for(let i=0;i<12;i++) {
  const agent=new http.Agent({keepAlive:true,maxSockets:1});
  try {
    await pause(1750+(i*47)%179);
    fresh.push(await sample(agent,false));
    await pause(1750+(i*71)%181);
    idle.push(await sample(agent,true));
  } finally {agent.destroy();}
}
for(const [label,values] of [['new',fresh],['reused',idle]]){
  values.sort((a,b)=>a-b);
  const mid=values.length/2;
  console.log('PASS',label,values.length,'idle pings, median ms',
    ((values[mid-1]+values[mid])/2).toFixed(1),'samples',values.map(v=>v.toFixed(1)).join(' '));
}
