// Disposable QEMU only, first subnet. Start with the status window in front,
// default window positions. Uses only synthetic content.
import http from 'node:http';
import {connect,bearer} from './pink-client.mjs';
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

const post=async (data,auth=false)=>new Promise((resolve,reject)=>{
  const body=JSON.stringify(data);
  const req=http.request({hostname:'127.0.0.1',port:19862,method:'POST',path:'/mcp',
    agent:false,headers:{...(auth?{Authorization:bearer(profile(true),true)}:{}),host:'10.0.2.15:19862','mcp-protocol-version':'2025-11-25',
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
const checkLog=async()=>guest(async call=>{
  const win=await call('get_window_controls',{owner:'PinkMCP',title:'Request Log'});
  assert.ok(win.matched);
  assert.deepEqual(win.controls.filter(c=>c.type==='button').map(c=>c.label).sort(),['Clear Log','View Request']);
  assert.ok(!win.controls.some(c=>c.label==='Capture Bodies'));
});
const toggle=async()=>{
  q('status-window');
  q('copy-url-shortcut');
  await guest(async call=>assert.equal(await call("get_clipboard"),"http://10.0.2.15:19862/mcp"));
  await move(269,119);
  for(let i=0;i<2;i++){
    q('click');closed();q('click');open();
  }
  q('stop-during-read');closed();q('toggle-server');open();
  console.log('PASS Stop/Start button twice, in-flight revocation and restart, same app');
  q('show-log');
};

const firstRow=async()=>{
  q('show-log','oldest');
  await move(196,225);q('double-click');
};
const restart=async()=>{
  q('quit-app');closed();
  q('select-pink','open');closed();q('toggle-server');
  await pause(750);open();
};
const retained=async()=>{
  await guest(async call=>{for(let i=0;i<145;i++)assert.equal(await call('ping'),'pong');});
  await pause(450);
  assert.equal(await clipboard(),JSON.stringify(example));
  await restart();
  await firstRow();
  assert.equal(await clipboard(),JSON.stringify(example));
  q('close-log','show-log','clear-log','cancel-preferences');
  await firstRow();
  assert.equal(await clipboard(),JSON.stringify(example));
  console.log("PASS 145 more requests, relaunch and cancelled Clear Log preserve the original body");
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
  await checkLog();
  await inspect(example);
  await inspectControls(true);
  assert.equal(await clipboard(),JSON.stringify(example));
  console.log('PASS always-on body with two-button Request Log');
  await retained();
  await large();
  await maximum();
  q('close-log','show-log','clear-log','return');
  await pause(700);
  await restart();
  await firstRow();
  await inspectControls(true);
  // The first entry after a confirmed Clear Log and restart must be fresh discovery.
  const body=JSON.parse(await clipboard());
  assert.ok(['server/discover','initialize'].includes(body.method),body.method);
  q('close-log','status-window');
  console.log('PASS Clear Log, relaunch and automatic capture of initial discovery');
};
const denied=async()=>{
  q('show-log');
  await checkLog();
  await move(196,225);
  q('clear-log','return');await pause(700);
  assert.equal(await post(example),401);
  assert.equal(await post({...example,method:'invalid'},true),200);
  const ok={...example,id:94};
  assert.equal(await post(ok,true),200);
  await pause(600);q('double-click');
  await inspectControls(true);
  assert.equal(await clipboard(),JSON.stringify(ok));
  q('close-log','status-window');
  console.log('PASS rejected and invalid requests skipped, first disk entry exactly matches authorized JSON without headers');
};
// Use only with tools/pink-qemu.sh upgrade, starting at the stopped 0.4.0 app.
const upgrade=async()=>{
  const version=async expected=>{
    const {client,close}=await connect(profile(true),'127.0.0.1',true);
    try {assert.equal(client.getServerVersion().version,expected);}finally{await close();}
  };
  closed();
  q('toggle-server','return','show-log');
  await pause(700);
  await version('0.4.0');
  await move(45,398);q('click','return');await pause(500);
  await inspect(example);
  assert.equal(await clipboard(),JSON.stringify(example));
  showLog();await move(45,398);q('click','status-window');
  await restart();
  await version('0.4.1');
  await firstRow();
  assert.equal(await clipboard(),JSON.stringify(example));
  showLog();await checkLog();
  const current={...example,id:401};
  await inspect(current);
  assert.equal(await clipboard(),JSON.stringify(current));
  q('close-log','status-window');
  console.log('PASS 0.4.0 log survived, 0.4.1 recorded new JSON automatically despite prior capture being off');
};
if(process.argv.includes('--upgrade')){
  assert.equal(process.env.PINK_LAB_MODE,'http');
  await upgrade();
}else if(process.env.PINK_LAB_MODE==='http-bearer')await denied();
else {
  assert.equal(process.env.PINK_LAB_MODE,'http');
  await toggle();
  await demo();
}
