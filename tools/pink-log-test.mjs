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
    const r=await client.callTool({name,arguments:args});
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
  q("clear-log","return");await pause(700);
  assert.equal(await post(data),code);
  await pause(550);
  q('double-click');
};
const example={jsonrpc:"2.0",id:76,method:"tools/call",params:{name:"screenshot",arguments:{x:22,y:43,width:40,height:20,step:2}}};
const clipboard=async()=>{q("copy-detail");await pause(500);let s;await guest(async call=>s=await call("get_clipboard"));return s;};
const inspectControls=async enabled=>guest(async call=>{
  const controls=await call("get_window_controls",{title:"Request Detail",owner:"PinkMCP"});
  assert.ok(controls.matched && controls.controls.some(c=>c.label==="Copy All" && c.enabled===enabled));
});
const showLog=()=>q('close-log','show-log');
const endCapture=async()=>{showLog();await move(45,398);q('click','status-window');};
const missing=async()=>{
  await inspect(example);
  await inspectControls(false);
  console.log('PASS Capture Bodies off initially, Copy All disabled');
  showLog();
};
const toggle=async()=>{
  q('status-window');
  await move(320,94);
  q('click');
  await guest(async call=>assert.equal(await call("get_clipboard"),"http://10.0.2.15:19862/mcp"));
  await move(299,128);
  for(let i=0;i<2;i++){
    q('click');closed();q('click');open();
  }
  q('stop-during-read');closed();q('toggle-server');open();
  console.log('PASS Stop/Start button twice, in-flight revocation and restart, same app');
  q('show-log');
};

const startCapture=async()=>{
  await move(45,398);
  q('click','return');await pause(400);
};
const firstRow=async()=>{
  q('show-log','oldest');
  await move(196,225);q('double-click');
};
const restart=async()=>{
  q('quit-app');closed();
  q('select-pink','open','toggle-server','return');
  await pause(750);open();
};
const retained=async()=>{
  await guest(async call=>{for(let i=0;i<145;i++)assert.equal(await call('ping'),'pong');});
  await pause(450);
  assert.equal(await clipboard(),JSON.stringify(example));
  await endCapture();
  await restart();
  await firstRow();
  assert.equal(await clipboard(),JSON.stringify(example));
  q('close-log','show-log','clear-log','cancel-preferences');
  await firstRow();
  assert.equal(await clipboard(),JSON.stringify(example));
  console.log("PASS 145 more requests, capture off, relaunch and cancelled Clear Log preserve the original body");
  showLog();
};
const large=async()=>{
  const data=Buffer.alloc(16384,0x41).toString('base64');
  const path='Untitled:Log '+Date.now().toString(36);
  const args={filename:'sample.dat',macbinary:false,path,data};
  const upload={jsonrpc:'2.0',id:111,method:'tools/call',params:{name:'upload_file',arguments:args}};
  await inspect(upload);
  await move(165,323);q('click');
  await guest(async call=>{
    assert.equal(await call('get_clipboard'),JSON.stringify(upload));
    const file=await call('download_file',{filename:args.filename,macbinary:false,path});
    assert.equal(file.data,data);
  });
  console.log('PASS Copy All returns the complete '+JSON.stringify(upload).length+'-byte upload body, guest file confirmed');
  showLog();
};

const maximum=async()=>{
  const body={jsonrpc:'2.0',id:42,method:'ping',params:{fixture:""}};
  const n=49152-JSON.stringify(body).length;
  body.params.fixture=Array.from({length:24},(_,i)=>String.fromCharCode(65+i).repeat(2048)).join('').slice(0,n);
  const expected=JSON.stringify(body);
  assert.equal(expected.length,49152);
  await inspect(body);
  await inspectControls(true);
  for(let i=0;i<24;i++){
    if(i)q('next-page');
    const page=await clipboard();
    assert.ok(page===expected.slice(2048*i,2048*(i+1)),'Incorrect page '+(i+1));
  }
  q('previous-page');
  assert.equal(await clipboard(),expected.slice(-4096,-2048));
  console.log('PASS 49,152 bytes read back through 24 TextEdit pages, forward and back');
};
const demo=async()=>{
  await missing();
  await startCapture();
  await inspect(example);
  assert.deepEqual(JSON.parse(await clipboard()),example);
  console.log('PASS double-click, Select All and Copy preserve a benign JSON-RPC call');
  await retained();
  await missing();
  await startCapture();
  await large();
  await maximum();
  await endCapture();
  q('show-log','clear-log','return');
  await pause(700);
  await restart();
  // Fresh initialization is not captured. No prior body should be available.
  await firstRow();
  await inspectControls(false);
  q('close-log','status-window');
  console.log('PASS Clear Log, relaunch and Capture Bodies off');
};
const denied=async()=>{
  q('show-log');
  await startCapture();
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
