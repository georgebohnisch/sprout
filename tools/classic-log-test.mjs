// Disposable QEMU only, first subnet. Start with the status window in front,
// default window positions. Uses only synthetic content.
import http from 'node:http';
import {writeFileSync} from 'node:fs';
import {appVersion} from './classic-release.mjs';
import net from 'node:net';
import {connect,bearer} from './classic-client.mjs';
import {labProfile} from './classic-profile.mjs';
import {setTimeout as pause} from 'node:timers/promises';
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
const node=(...args)=>execFileSync(process.execPath,args,{stdio:'inherit',env:{...process.env,NATIVE_CLASSIC:'1'}});
const q=(...actions)=>node('tools/native-qmp.mjs', ...actions);
const closed=()=>node('tools/classic-boundary.mjs','closed');
const open=()=>node('tools/sprout.mjs','check','--lab');
const guest=async callback=>{
  const {client,close}=await connect(labProfile(),'127.0.0.1',true);
  const call=async (name,args={})=>{
    const r=await client.callTool({name,arguments:args});
    assert.ok(!r.isError,name);
    return r.structuredContent??(r.content[0].text??r.content[0]);
  };
  try{await callback(call);}finally{await close();}
};
const move=async(x,y)=>guest(async call=>await call("mouse_move",{x,y}));

const post=async (data,auth=false,readReply=false)=>new Promise((resolve,reject)=>{
  const body=JSON.stringify(data);
  const req=http.request({hostname:'127.0.0.1',port:19862,method:'POST',path:'/mcp',
    agent:false,headers:{...(auth?{Authorization:bearer(labProfile(),true)}:{}),host:'10.0.2.15:19862','mcp-protocol-version':'2025-11-25',
      accept:'application/json, text/event-stream','content-type':'application/json','content-length':Buffer.byteLength(body)},
    signal:AbortSignal.timeout(6000)},res=>{
      let text='';
      if(readReply)res.setEncoding('utf8').on('data',s=>text+=s);
      else res.resume();
      res.on('error',reject);
      res.on('end',()=>{try{resolve(readReply?JSON.parse(text):res.statusCode);}catch(e){reject(e);}});
    });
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
const displayed=data=>JSON.stringify(data,null,2);
const clipboard=async()=>{q("copy-detail");await pause(500);let s;await guest(async call=>s=await call("get_clipboard"));return s.replaceAll('\r','\n');};
const inspectControls=async enabled=>guest(async call=>{
  const controls=await call("get_window_controls",{title:"Request Detail",owner:"Sprout"});
  assert.ok(controls.matched && controls.controls.some(c=>c.label==="Copy All" && c.enabled===enabled));
});
const showLog=()=>q('close-log','show-log');
const jsonDetail=async()=>{
  const capture=async file=>{
    await move(590,375);
    const {client,close}=await connect(labProfile(),'127.0.0.1',true);
    try{
      const shot=await client.callTool({name:'screenshot',arguments:{window:true,owner:'Sprout',title:'Request Detail',color:'rgb'}});
      assert.equal(shot.content[0].mimeType,'image/png');
      const png=Buffer.from(shot.content[0].data,'base64');
      if(file)writeFileSync('scratch/classic/'+file+'.png',png);
      return png;
    }finally{await close();}
  };
  q('show-log');await pause(500);
  const request={...example,params:{name:'list_fonts',arguments:{name:'Geneva',detailed:true}}};
  await inspect(request);
  await inspectControls(true);
  await capture('json-example');
  assert.equal(await clipboard(),displayed(request));
  await move(165,323);q('click');
  await guest(async call=>assert.equal(await call('get_clipboard'),JSON.stringify(request)));
  showLog();
  const missing={...example,params:{name:'read_text',arguments:{path:'Untitled:Absent fixture 042'}}};
  await inspect(missing);
  q('next-page');
  await capture('json-detail');
  assert.equal(await clipboard(),displayed(missing));
  showLog();
  const rows={jsonrpc:'2.0',id:82,method:'ping',params:{items:Array.from({length:32},(_,i)=>i)}};
  await inspect(rows);
  const top=await capture();
  q('newest'); // End
  assert.ok(!top.equals(await capture()),'End should scroll the styled text');
  q('oldest'); // Home
  assert.ok(top.equals(await capture()),'Home should restore the first line');
  assert.equal(await clipboard(),displayed(rows));
  q('close-log','close-log','status-window');
  console.log('PASS formatted request, original Copy All, request following an error and styled scrolling');
};
const checkLog=async()=>guest(async call=>{
  const win=await call('get_window_controls',{owner:'Sprout',title:'Request Log'});
  assert.ok(win.matched);
  assert.deepEqual(win.controls.filter(c=>c.type==='button').map(c=>c.label).sort(),['Clear Log','View Request']);
  assert.ok(!win.controls.some(c=>c.label==='Capture Bodies'));
});
const toggle=async()=>{
  // First Start must leave only the status window. Keep an explicitly
  // opened log through a stop/start, and record the ping made while hidden.
  const visible=async expected=>guest(async call=>{
    assert.equal((await call('list_windows')).includes('Request Log'),expected);
    assert.equal(await call('ping'),'pong');
  });
  await visible(false);
  // These formerly ran a nested modal event loop, blocking the next request.
  for(const [action,title,label] of [['about','About Sprout','OK'],['clear-log','Clear Log','Cancel']]){
    q(action);
    await guest(async call=>{
      assert.equal(await call('ping'),'pong');
      const state=await call('get_front_state',{owner:'Sprout',title});
      assert.ok(state.dialog && state.controls.some(b=>b.label===label));
      if(action==='about'){
        assert.ok(state.text.includes(`Version ${appVersion}`));
        assert.ok(state.text.includes('Model Context Protocol server for PowerPC Macs'));
        const shot=await call('screenshot',{window:true,owner:state.owner,title});
        assert.equal(shot.width,state.bounds.right-state.bounds.left);
        assert.equal(shot.height,state.bounds.bottom-state.bounds.top);
      }else assert.ok(state.text.includes('cannot undo'));
      const b=state.controls.find(c=>c.label===label).bounds;
      await call('mouse_move',{x:(b.left+b.right)>>1,y:(b.top+b.bottom)>>1});
      q('click');
      assert.equal((await call('get_front_state')).title,'Sprout');
    });
  }
  q('about','return');
  await guest(async call=>assert.equal((await call('get_front_state')).title,'Sprout'));
  q('preferences','command-s');
  await guest(async call=>{
    const state=await call('get_front_state',{owner:'Sprout'});
    const launch=state.controls.find(c=>c.label==='Launch at startup');
    assert.ok(launch && launch.type==='checkbox');
    assert.equal(launch.value,0);
  });
  q('cancel-preferences','status-window');
  console.log('PASS About and Clear Log stay responsive, normal mouse dismissal, checkbox value and Command-S');
  q('show-log');
  await checkLog();
  q('status-window','toggle-server');closed();q('toggle-server');
  await visible(true);
  q('show-log','close-log','status-window');
  await visible(false);
  console.log('PASS initial log closed, manual Show Log, retained across restart and hidden again');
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
  q('select-sprout','open');closed();q('toggle-server');
  await pause(750);open();
};
const retained=async()=>{
  await guest(async call=>{for(let i=0;i<145;i++)assert.equal(await call('ping'),'pong');});
  await pause(450);
  assert.equal(await clipboard(),displayed(example));
  await restart();
  await firstRow();
  assert.equal(await clipboard(),displayed(example));
  q('close-log','show-log','clear-log','cancel-preferences');
  await firstRow();
  assert.equal(await clipboard(),displayed(example));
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
    const copy=await call('get_clipboard');
    assert.ok(copy.length<512 && !copy.includes(data.slice(0,32)));
    assert.deepEqual(JSON.parse(copy),{...upload,params:{...upload.params,
      arguments:{...args,data:'[binary data omitted]'}}});
    const file=await call('download_file',{filename:args.filename,macbinary:false,path});
    assert.equal(file.data,data);
  });
  console.log('PASS upload metadata and omission marker in Copy All, 16 KiB guest file byte-for-byte');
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
  let shown='';
  for(let i=0;i<24;i++){
    if(i)q('next-page');
    const page=await clipboard();
    shown+=page;
  }
  assert.ok(shown===displayed(body),'Formatted pages do not reassemble into a single request');
  q('previous-page');
  assert.equal(await clipboard(),expected.slice(-4096,-2048));
  console.log('PASS 49,152 bytes read back through 24 TextEdit pages, forward and back');
};
const demo=async()=>{
  await checkLog();
  await inspect(example);
  await inspectControls(true);
  assert.equal(await clipboard(),displayed(example));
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
// Only this loopback-only lab uses synthetic fixtures and clears its guest log.
const resetLog=async()=>{
  showLog();
  await move(196,225);
  q('clear-log','return');await pause(600);
};
const firstDiagnostic=async body=>{
  await pause(500);
  q('double-click');
  let error;
  await guest(async call=>{
    const r=await call('get_window_controls',{title:'Request Detail',owner:'Sprout'});
    assert.ok(r.matched);
    const copy=r.controls.find(c=>c.label==='Copy Error'&&c.enabled);
    assert.ok(copy);
    assert.equal(r.controls.some(c=>c.label==='Request'&&c.enabled),body);
    const {left,top,right,bottom}=copy.bounds;
    await call('mouse_move',{x:(left+right)>>1,y:(top+bottom)>>1});
    q('click');
    error=await call('get_clipboard');
  });
  assert.doesNotMatch(error,/private-fixture|Authorization|[0-9a-f]{32}/i);
  return error;
};
const denied=async()=>{
  await resetLog();
  assert.equal(await post({...example,id:'private-fixture'}),401);
  assert.match(await firstDiagnostic(false),/HTTP 401\s+Unauthorized/);
  await resetLog();
  assert.equal(await post({...example,method:'private-fixture'},true),200);
  assert.match(await firstDiagnostic(false),/JSON-RPC -32601\s+Method not found/);
  await resetLog();
  const ok={...example,id:94};
  assert.equal(await post(ok,true),200);
  await pause(600);q('double-click');
  await inspectControls(true);
  assert.equal(await clipboard(),displayed(ok));
  q('close-log','status-window');
  console.log('PASS rejected and invalid requests have only safe reasons, authorized JSON matches without headers');
};
const errors=async()=>{
  q('show-log');
  await pause(350);
  const waiting=post({...example,params:{name:'wait_for_screen_change',
    arguments:{x:22,y:105,width:120,height:30,timeout_ms:4000}}},false,true);
  await pause(450);
  q('close-log','status-window');
  const change=(await waiting).result.structuredContent;
  assert.ok(change.matched && change.changed && change.elapsedMs>0 && change.pngBytes===0);
  const pending=assert.rejects(post({...example,params:{name:'wait_for_process',
    arguments:{name:'Missing process',timeout_ms:10000}}}),e=>e.code==='ECONNRESET');
  await pause(500);
  q('toggle-server');
  await pending;
  closed();
  q('toggle-server');
  console.log('PASS local window change during screen wait and local Stop during process wait');
  await resetLog();
  const script={...example,params:{name:'execute_applescript',
    arguments:{source:'error "private-fixture" number -1234'}}};
  const runtime=await post(script,false,true);
  assert.equal(runtime.result.content[0].text,'AppleScript runtime (-1234): private-fixture');
  assert.equal(await firstDiagnostic(true),'AppleScript runtime (-1234)');
  q('next-page');
  assert.equal(await clipboard(),displayed(script));
  q('close-log','status-window');
  console.log('PASS script request retained, diagnostic has stage and number without free-form response');

  const source='repeat 5000000 times\nset x to 123\nend repeat\nreturn 0';
  const interrupted=assert.rejects(post({...example,params:{name:'execute_applescript',
    arguments:{source,timeout_ms:10000}}}),e=>e.code==='ECONNRESET');
  await pause(600);
  q('toggle-server');
  await interrupted;
  closed();
  q('toggle-server');
  await guest(async call=>assert.equal((await call('execute_applescript',{source:'return 24'})).result,'24'));
  console.log('PASS local Stop during execution disconnected the client and the next Start ran a fresh script');
  const invalid={...example,params:{name:'ping',arguments:{unknown:'private-fixture'}}};
  await resetLog();
  const bad=await post(invalid,false,true);
  assert.ok(bad.result.isError && !bad.error);
  const diagnostic=await firstDiagnostic(false);
  assert.ok(diagnostic.includes(bad.result.content[0].text) && !diagnostic.includes('private-fixture'));
  console.log('PASS Copy Error matches validation result with no rejected body');
  await resetLog();
  const status=await new Promise((resolve,reject)=>{
    const s=net.createConnection({host:'127.0.0.1',port:19862},()=>{
      s.write('POST /mcp HTTP/1.1\r\nHost: 10.0.2.15:19862\r\nX-Lab: private-fixture');
    });
    s.setTimeout(14000,()=>s.destroy(new Error('Timeout test stalled')));
    s.on('error',reject);
    s.on('data',data=>{resolve(data.toString().split('\r')[0]);s.destroy();});
  });
  assert.match(status,/408 Request Timeout/);
  const timeout=await firstDiagnostic(false);
  assert.match(timeout,/Request Timeout/);
  assert.match(timeout,/HTTP 408/);
  console.log('PASS incomplete request produces an HTTP 408 diagnostic and retains no payload');
  await resetLog();
  const missing={...example,params:{name:'read_text',arguments:{path:'Untitled:Absent fixture 042'}}};
  const reply=await post(missing,false,true);
  assert.equal(reply.result.isError,true);
  const expected=reply.result.content[0].text;
  assert.match(expected,/-43/);
  assert.equal(await firstDiagnostic(true),expected);
  q('next-page');
  assert.equal(await clipboard(),displayed(missing));
  q('previous-page');
  assert.equal(await clipboard(),expected);
  q('close-log','status-window');
  await restart();
  await firstRow();
  assert.equal(await clipboard(),expected);
  q('next-page');
  assert.equal(await clipboard(),displayed(missing));
  q('previous-page');
  console.log('PASS error and request pages both survived quit/relaunch. Actual tool reply:',expected);
};
// Use only with tools/classic-qemu.sh upgrade, starting at the stopped 0.4.9 app.
const upgrade=async()=>{
  const version=async expected=>{
    const {client,close}=await connect(labProfile(),'127.0.0.1',true);
    try {assert.equal(client.getServerVersion().version,expected);}finally{await close();}
  };
  closed();
  q('toggle-server','show-log');
  await pause(700);
  await version('0.4.9');
  await inspect(example);
  assert.equal(await clipboard(),JSON.stringify(example));
  q('close-log','status-window');
  await restart();
  await version(appVersion);
  await firstRow();
  assert.equal(await clipboard(),displayed(example));
  showLog();await checkLog();
  const current={...example,id:402};
  await inspect(current);
  assert.equal(await clipboard(),displayed(current));
  q('close-log','status-window');
  console.log('PASS 0.4.9 journal read intact,',appVersion,'recorded new JSON without conversion');
};
if(process.argv.includes('--binary')){
  assert.equal(process.env.CLASSIC_MCP_LAB_MODE,'http');
  q('status-window','show-log');
  await large();
  q('close-log','status-window');
}else if(process.argv.includes('--json')){
  assert.equal(process.env.CLASSIC_MCP_LAB_MODE,'http');
  await jsonDetail();
}else if(process.argv.includes('--upgrade')){
  assert.equal(process.env.CLASSIC_MCP_LAB_MODE,'http');
  await upgrade();
}else if(process.argv.includes('--errors')){
  assert.equal(process.env.CLASSIC_MCP_LAB_MODE,'http');
  await errors();
}else if(process.env.CLASSIC_MCP_LAB_MODE==='http-bearer')await denied();
else {
  assert.equal(process.env.CLASSIC_MCP_LAB_MODE,'http');
  await toggle();
  await demo();
}
