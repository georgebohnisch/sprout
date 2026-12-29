// Optional regression for the 1024x768 OS 9.2.1 lab with GameBox Classic 1.1.0.
// The default uses MCP throughout. --idle uses QMP only for the local
// Play click to simulate another operator. All recovery is via MCP.
import assert from 'node:assert/strict';
import {setTimeout as pause} from 'node:timers/promises';
import {crc32,inflateSync} from 'node:zlib';
import {execFileSync} from 'node:child_process';
import {connect} from './classic-client.mjs';
import {labProfile} from './classic-profile.mjs';
import {checkCatalog} from './classic-release.mjs';

const dir=labProfile();
const session=()=>connect(dir,'127.0.0.1',true);
let sdk=await session();
async function call(name,args={},error=false) {
  const result=await sdk.client.callTool({name,arguments:args});
  assert.equal(!!result.isError,error,name);
  return result.content[0];
}

// Compare small, stable RGB patches, excluding the cursor, clock and desktop.
// Classic MCP emits unfiltered, 8-bit RGB scanlines in the default PNG.
const region={x:265,y:112,width:494,height:252};
async function screen(args=region) {
  const image=await call('screenshot',args);
  assert.equal(image.mimeType,'image/png');
  const png=Buffer.from(image.data,'base64');
  const w=png.readUInt32BE(16),h=png.readUInt32BE(20),chunks=[];
  assert.deepEqual([w,h,png[24],png[25]],[args.width??1024,args.height??768,8,2]);
  for(let i=8;i<png.length;){
    const n=png.readUInt32BE(i);
    assert.ok(i+n+12<=png.length);
    if(png.toString('ascii',i+4,i+8)==='IDAT') chunks.push(png.subarray(i+8,i+8+n));
    i+=n+12;
  }
  const pitch=w*3+1;
  const pixels=inflateSync(Buffer.concat(chunks),{maxOutputLength:pitch*h});
  assert.equal(pixels.length,pitch*h);
  return (x,y,width,height)=>{
    let sum=0;
    for(let row=y;row<y+height;++row){
      assert.equal(pixels[row*pitch],0);
      const start=row*pitch+1+x*3;
      sum=crc32(pixels.subarray(start,start+width*3),sum);
    }
    return sum;
  };
}

try {
  await call('activate_app',{name:'GameBox'});
  assert.match((await call('get_front_window')).text,/GameBox\s+256,109,769,379/);
  await call('mouse_move',{x:499,y:156});
  const ready=await screen();
  assert.equal(ready(328,33,52,25),0xf953a5cf,'Select the disposable Jelly fixture');
  if(process.argv.includes('--idle')){
    // Hold a reusable connection while a *local* event opens the dialog.
    await call('ping');
    execFileSync(process.execPath,['tools/native-qmp.mjs','click'],
      {env:{...process.env,NATIVE_CLASSIC:'1'}});
  }else await call('click',{x:499,y:156}); // Play
  await pause(700);
  const prompt=await screen();
  assert.equal(prompt(128,64,261,24),0xf90e217f,'Expected identifier prompt');
  console.log('PASS Play returned and MCP captured the GameBox identifier prompt');
  await sdk.close();
  sdk=await session();
  checkCatalog((await sdk.client.listTools()).tools);
  assert.equal((await call('ping')).text,'pong');
  assert.match((await call('get_front_window',{},true)).text,/busy/);
  await screen({});
  await call('mouse_move',{x:438,y:288});
  const moved=await screen();
  assert.equal(moved(128,64,261,24),0xf90e217f);
  assert.notEqual(moved(166,168,28,26),prompt(166,168,28,26),'Cursor did not move to No');
  console.log('PASS fresh MCP session, discovery, limited tools, full PNG and mouse_move');
  await call('click',{x:438,y:288}); // No
  await pause(550);
  assert.equal((await screen())(128,64,261,24),0x807bd974,'Expected Launch cancelled');
  await call('key_press',{key:'return'}); // only OK remains
  await pause(650);
  assert.match((await call('get_front_window')).text,/GameBox\s+256,109,769,379/);
  assert.equal((await screen())(328,33,52,25),0xf953a5cf);
  console.log('PASS No, Launch cancelled, Return and recovery of normal window inspection');
} finally {
  await sdk.close();
}
