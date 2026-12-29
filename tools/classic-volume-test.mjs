// Requires tools/classic-qemu.sh volume, the default port and the local Start button.
// Finder ejects the guest's disposable data CD, QMP reinserts it. No MCP request
// changes a volume, and no disk or share from the host is available to the guest.
import assert from 'node:assert/strict';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {setTimeout as pause} from 'node:timers/promises';
import {connect,modeOptions} from './classic-client.mjs';
import {labProfile,port} from './classic-profile.mjs';

// Keep the SDK event loop free to observe idle socket closure during Finder input.
async function run(script,...args){
  const {stdout}=await promisify(execFile)(process.execPath,['tools/'+script+'.mjs',...args],
    {env:{...process.env,NATIVE_CLASSIC:'1'}});
  if(stdout)process.stdout.write(stdout);
}
const q=(...args)=>run('native-qmp',...args);
assert.equal(port,'19862');
const {mode}=modeOptions(true);
await q('fixture-status');
const {client,close}=await connect(labProfile(),'127.0.0.1',true);
const call=async(name,args={},error=false)=>{
  const r=await client.callTool({name,arguments:args});
  assert.equal(!!r.isError,error,name+' '+r.content[0].text?.slice(0,100));
  return r.structuredContent??r.content[0].text;
};
const volumes=async()=>(await call('get_volumes')).trimEnd().split(/\r?\n/).map(v=>v.split(':\t')[0]);
const disc='Volume Fixture';
function check(r,state){
  assert.equal(r.matched,true);
  assert.equal(r.timedOut,false);
  assert.equal(r.name,disc);
  assert.equal(r.state,state);
  assert.equal(r.path,state==='mounted'?disc+':':null);
}
async function transition(args,action,state){
  const [r]=await Promise.all([
    call('wait_for_volume',args), // test the actual default against CD spin-up
    pause(600).then(()=>q(action))
  ]);
  check(r,state);
  assert.ok(r.elapsedMs>=250,'The wait must be underway before the change');
  console.log('PASS',mode,'in-flight',state,'after',r.elapsedMs,'ms');
}
try{
  const before=await volumes();
  assert.ok(before.includes(disc));
  check(await call('wait_for_volume',{name:'volume fixture:',timeout_ms:0}),'mounted');
  const timeout=await call('wait_for_volume',{previous_names:before,timeout_ms:300},true);
  assert.ok(!timeout.matched && timeout.timedOut && timeout.elapsedMs>=300);
  console.log('PASS mounted now, case and colon handling, no change times out');
  await call('activate_app',{name:'Finder'});
  await q('close-windows','fixture-select');
  await transition({name:disc,state:'unmounted'},'fixture-eject','unmounted');
  const remaining=await volumes();
  assert.deepEqual(remaining.slice().sort(),before.filter(n=>n!==disc).sort());
  check(await call('wait_for_volume',{previous_names:before,state:'unmounted',timeout_ms:0}),'unmounted');
  await transition({previous_names:remaining},'fixture-load','mounted');
  assert.deepEqual((await volumes()).sort(),before.sort());
  check(await call('wait_for_volume',{name:disc,timeout_ms:0}),'mounted');
  console.log('PASS get_volumes agrees before, while ejected and after reinsertion');

  await call('activate_app',{name:'Classic MCP'});
  await q('status-window');
  const start=Date.now();
  let stopping=false;
  await Promise.all([
    assert.rejects(client.callTool({name:'wait_for_volume',
      arguments:{name:'Missing Test Disc',timeout_ms:10000}}),()=>stopping),
    pause(600).then(()=>{stopping=true;return q('toggle-server');})
  ]);
  assert.ok(Date.now()-start<6000,'Stop should interrupt the wait');
  await run('classic-boundary','closed');
  await q('toggle-server');
  console.log('PASS local Stop Server interrupted the pending wait');
}finally{await close();}
await run('classic-sdk');
