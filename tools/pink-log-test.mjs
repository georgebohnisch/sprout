// Disposable QEMU only, first subnet. Start with the status window in front,
// default window positions and Capture Bodies off. Uses only synthetic content.
import http from 'node:http';
import {connect} from './pink-client.mjs';
import {profile} from './pink-profile.mjs';
import {setTimeout as pause} from 'node:timers/promises';
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
const node=(...args)=>execFileSync(process.execPath,args,{stdio:'inherit',env:{...process.env,NATIVE_PINK:'1'}});
const q=(...actions)=>node('tools/native-qmp.mjs', ...actions);
const closed=()=>node('tools/pink-boundary.mjs','closed');
const open=()=>node('tools/pink.mjs','check','--lab');
const guest=async callback=>{
  const {client,close}=await connect(profile(true),'127.0.0.1',true);
  const call=async (name,args={})=>{
    const r=await client.callTool({name:'classic_mac_'+name,arguments:args});
    assert.ok(!r.isError,name);
    return r.structuredContent??(r.content[0].text??r.content[0]);
  };
  try{await callback(call);}finally{await close();}
};
const move=async(x,y)=>guest(async call=>await call("mouse_move",{x,y}));

const post=async data=>new Promise((resolve,reject)=>{
  const body=JSON.stringify(data);
  const req=http.request({hostname:'127.0.0.1',port:19862,method:'POST',path:'/mcp',
    agent:false,headers:{host:'10.0.2.15:19862','mcp-protocol-version':'2025-11-25',
      accept:'application/json, text/event-stream','content-type':'application/json','content-length':Buffer.byteLength(body)},
    signal:AbortSignal.timeout(6000)},res=>{res.resume();res.on('end',()=>resolve(res.statusCode));});
  req.on('error',reject);req.end(body);
});
const inspect=async(data,code=200)=>{
  await move(196,225);
  // The guest processes the local menu shortcut on its next cooperative yield.
  q("clear-log");await pause(700);
  assert.equal(await post(data),code);
  await pause(550);
  q('double-click');
};
const example={jsonrpc:"2.0",id:76,method:"tools/call",params:{name:"classic_mac_screenshot",arguments:{x:22,y:43,width:40,height:20,step:2}}};
const clipboard=async()=>{q("copy-detail");await pause(500);let s;await guest(async call=>s=await call("get_clipboard"));return s;};
const inspectControls=async enabled=>guest(async call=>{
  const controls=await call("get_window_controls",{title:"Request Detail",owner:"PinkMCP"});
  assert.ok(controls.matched && controls.controls.some(c=>c.label==="Copy" && c.enabled===enabled));
});
const showLog=()=>q('close-log','show-log');
const endCapture=async()=>{showLog();await move(45,398);q('click','status-window');};
const missing=async()=>{
  await inspect(example);
  await inspectControls(false);
  console.log('PASS Capture Bodies off initially, Copy disabled');
  showLog();
};
const eviction=async()=>{
  await guest(async call=>{for(let i=0;i<9;i++)assert.equal(await call("ping"),"pong");});
  await pause(480);
  await inspectControls(false);
  console.log("PASS open detail evicted and Copy disabled");
};
const overlimit=async()=>{
  showLog();
  await inspect({jsonrpc:"2.0",id:42,method:"ping",params:{privateField:"synthetic-secret".repeat(1900),_meta:{note:"synthetic-secret"}}});
  const copy=await clipboard();
  assert.ok(copy.includes("[redacted]")&&!copy.includes("synthetic-secret")&&!copy.includes("privateField")&&copy.length<1024);
  assert.equal(JSON.parse(copy).id,42);
  console.log('PASS oversized synthetic request reduced and redacted');
};
const toggle=async()=>{
  q('status-window');
  await move(299,145);
  for(let i=0;i<2;i++){
    q('click');closed();q('click');open();
  }
  q('stop-during-read');closed();q('toggle-server');open();
  console.log('PASS Stop/Start button twice, in-flight revocation and restart, same app');
  q('show-log');
};
const demo=async()=>{
  await missing();
  await move(45,398);
  q('click');
  await inspect(example);
  assert.deepEqual(JSON.parse(await clipboard()),example);
  console.log('PASS double-click, Select All and Copy preserve a benign JSON-RPC call');
  await eviction();
  await overlimit();
  showLog();
  await move(195,225);
  q('clear-log');await pause(700);
  assert.equal(await post(example),200);
  await pause(550);q('click');
  await move(290,397);q('click');
  await inspectControls(true);
  await endCapture();
  console.log("PASS native request inspector on Mac OS 9");
};
const denied=async()=>{
  q('show-log');
  await move(45,398);q('click');
  await inspect(example,401);
  await inspectControls(false);
  await endCapture();
  console.log("PASS no body available for denied request");
};
if(process.env.PINK_LAB_MODE==='http-bearer')await denied();
else {
  assert.equal(process.env.PINK_LAB_MODE,'http');
  await toggle();
  await demo();
}
