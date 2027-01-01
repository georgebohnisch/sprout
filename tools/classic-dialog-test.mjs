// Restricted QEMU only. The disposable foreground fixture never opens user data.
import assert from 'node:assert/strict';
import {setTimeout as pause} from 'node:timers/promises';
import {connect,modeOptions} from './classic-client.mjs';
import {labProfile} from './classic-profile.mjs';
import {decodePng} from './classic-png.mjs';

const mode=modeOptions(true).mode;
const observations=[];
const {client,close}=await connect(labProfile(),'127.0.0.1',true,undefined,r=>observations.push(r));
async function call(name,args={},error=false) {
  const r=await client.callTool({name,arguments:args});
  assert.equal(!!r.isError,error,name+' '+(r.content[0].text??'image'));
  return r.structuredContent??r.content[0].text;
}
const front=()=>call('get_front_window');
const menu=(item,fail=false)=>call('menu_select',{menu:'File',item},fail);

try {
  if(process.argv.includes('--deadlines')) {
    // Keep a single connection for longer than the old two-minute lifetime.
    // Stay below the 16-request cap and leave the 30-second idle limit intact.
    await call('ping');
    for(let n=0;n<6;n++) {
      await pause(21000);
      assert.equal(await call('ping'),'pong');
      assert.equal(observations.at(-1).reused,true);
    }
    await pause(32000);
    assert.equal(await call('ping'),'pong');
    assert.equal(observations.at(-1).reused,false);
    console.log('PASS',mode,'one socket across 126 seconds of requests and idle release after 32 seconds');
  } else {
    const name='DialogTest';
    assert.ok(!(await call('list_processes')).includes(name));
    await call('launch_app',{path:'MCP TLS:'+name});
    assert.ok((await call('wait_for_window',{owner:name,title:'Fixture',timeout_ms:5000})).matched);
    const state=await call('get_menu_state',{owner:name,menu:'File',item:'Marked'});
    assert.equal(state.modifiers,'cmd,shift,opt,ctrl');
    assert.equal(state.shortcut,'M');
    assert.match(await call('get_menu_items',{menu:'File'}),/Marked\tM cmd,shift,opt,ctrl/);
    assert.equal((await call('get_menu_state',{menu:'File',item:'Normal'})).modifiers,'cmd');
    assert.match(await menu('Blocked',true),/disabled/);
    assert.match(await menu('Plain',true),/No supported/);
    assert.equal(await menu('Marked'),'OK');
    await pause(400);
    assert.match(await front(),/Fixture modifiers 6912 answer 0/);
    console.log('PASS',mode,'disabled and non-Command items refused, all four modifiers reached the guest');
    for(const [key,then,answer] of [['d',undefined,1],['l','front_state',2],['8','screenshot',2]]) {
      const nativePalette=key==='8';
      const before=Date.now();
      const trigger=await client.callTool({name:'key_press',arguments:{key,modifiers:'cmd',then}},
                                          {timeout:10000});
      assert.ok(!trigger.isError && trigger.content[0].text==='OK');
      if(then){
        assert.match(trigger.content[1].text,/Action sent.*unavailable.*busy.*Do not repeat/);
        assert.ok(Date.now()-before<10000);
        console.log('PASS',mode,then,'opened blocking dialog with 28 KiB stack, ack in',Date.now()-before,'ms');
      }else await pause(1850);
      assert.equal(await call('ping'),'pong');
      assert.match(await call('get_front_window',{},true),/Mac OS is busy/);
      const args=nativePalette?{color:'indexed'}:{detailed:true};
      const screenshot=await client.callTool({name:'screenshot',arguments:args});
      const png=decodePng(screenshot,8,nativePalette?3:2,256);
      assert.ok(png.width>=640 && png.height>=480);
      if(answer===1){
        const moved=await client.callTool({name:'mouse_move',arguments:{x:312,y:203,then:'front_state'}});
        assert.ok(!moved.isError);
        assert.equal(moved.content[0].text,'OK');
        assert.match(moved.content[1].text,/Action sent.*unavailable.*busy.*Do not repeat/);
        console.log('PASS',mode,'blocked follow-up preserves successful action without replay');
        await call('click',{x:312,y:203});
      }else await call('key_press',{key:'return'});
      await pause(600);
      assert.match(await front(),new RegExp('Fixture modifiers 6912 answer '+answer));
      console.log('PASS',mode,'blocking system-task service, fresh socket, full PNG,',
          nativePalette?'native 256-color palette and Return':answer===1?'RGB, mouse and click':'RGB and Return','and normal recovery');
    }
    const partial=await call('type_text',{text:'abc~'+'z'.repeat(124)},true);
    assert.match(partial,/Focus changed.*Posted [1-9]\d? of 128 characters/);
    assert.ok((await call('wait_for_process',{name,state:'exited'})).matched);
    assert.equal(await call('activate_app',{name:'Sprout'}),'OK');
    console.log('PASS',mode,'typed prefix on foreground change and app recovery',partial);
  }
} finally {await close();}
