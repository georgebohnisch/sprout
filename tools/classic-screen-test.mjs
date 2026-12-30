// Only the isolated "screen" lab contains the QuickDraw fixture.
import assert from 'node:assert/strict';
import {setTimeout as pause} from 'node:timers/promises';
import {connect} from './classic-client.mjs';
import {labProfile} from './classic-profile.mjs';
import {decodePng} from './classic-png.mjs';

const {client,close}=await connect(labProfile(),'127.0.0.1',true);
const name='ScreenTest', box={x:64,y:64,width:512,height:384};
async function call(name,args={},error=false) {
  const r=await client.callTool({name,arguments:args});
  assert.equal(!!r.isError,error,name+' '+(r.content[0]?.text??''));
  return r.structuredContent??r.content[0].text;
}
async function picture(args,format,entries) {
  return decodePng(await client.callTool({name:'screenshot',arguments:args}),format?8:1,format,entries);
}

async function check(bits,key) {
  assert.match(await call('get_front_window'),/^Front application: ScreenTest\n/);
  await call('key_press',{key,modifiers:'cmd'});
  const title='Grid '+bits+' err 0 table ';
  let win;
  for(let attempt=0;attempt<20;attempt++){
    win=await call('get_front_window');
    if(win.includes(title))break;
    await pause(100);
  }
  assert.ok(win.includes(title),win);
  const entries=bits===8?256:248;
  const rgb=await picture({...box,detailed:true},2);
  const index=await picture({...box,color:'indexed'},3,entries);
  const mono=await picture({...box,color:'mono'},0);
  const since=rgb.info.signature;
  assert.equal(index.info.signature,since);
  assert.equal(mono.info.signature,since);
  assert.equal((await call('screenshot',{...box,since,color:'indexed'})).changed,false);
  assert.ok((await call('wait_for_screen_change',{...box,since,timeout_ms:0},true)).timedOut);
  if(bits===8){
    const check=index.palette.reduce((previous,c)=>(31*previous+c)>>>0,0);
    assert.equal(check.toString(16).padStart(8,'0'),win.split(title)[1].slice(0,8));
  }
  const expand=v=>(v&248)|(v>>5);
  const level=v=>Math.round((v>>3)*5/31);
  for(let y=0;y<box.height;y++){
    for(let x=0;x<box.width;x++){
      const tile=Math.floor(y/24)*16+(x>>5);
      const pos=1+y*rgb.stride+3*x;
      if(bits===8){
        assert.equal(index.pixels[1+y*index.stride+x],tile);
        for(let c=0;c<3;c++)assert.equal(rgb.pixels[pos+c],index.palette[3*tile+c]);
      }else{
        assert.equal(rgb.pixels[pos],expand(tile));
        assert.equal(rgb.pixels[pos+1],expand((tile*17+21)&255));
        assert.equal(rgb.pixels[pos+2],expand(255-tile));
        const expected=36*level(tile)+6*level((tile*17+21)&255)+level(255-tile);
        assert.equal(index.pixels[1+y*index.stride+x],expected);
      }
      const luma=30*(rgb.pixels[pos]>>3)+59*(rgb.pixels[pos+1]>>3)+11*(rgb.pixels[pos+2]>>3);
      assert.equal(!!(mono.pixels[y*mono.stride+1+(x>>3)]&(128>>(x&7))),luma>=1550);
    }
  }
  for(const step of [2,3,4]){
    const crop={x:69,y:67,width:501,height:311,color:'indexed',...(step===3?{max_width:180}:{step})};
    const part=await picture(crop,3,entries);
    assert.equal(part.info.step,step);
    assert.deepEqual(part.palette,index.palette);
    for(let y=0;y<part.height;y++)
      for(let x=0;x<part.width;x++)
        assert.equal(part.pixels[y*part.stride+1+x],index.pixels[(3+y*step)*index.stride+6+x*step]);
  }
  console.log('PASS',bits,'bit QuickDraw grid, RGB, indexed PNG, mono, signatures and stepped crops');
}
try {
  await call('launch_app',{path:'MCP TLS:'+name});
  assert.ok((await call('wait_for_window',{owner:name,timeout_ms:5000})).matched);
  await check(32,'3');
  await check(16,'1');
  await check(8,'8');
  assert.match(await call('get_front_window'),/^Front application: ScreenTest\n/);
  await call('key_press',{key:'q',modifiers:'cmd'});
  assert.ok((await call('wait_for_process',{name,state:'exited',timeout_ms:5000})).matched);
  await call('activate_app',{name:'Sprout'});
} finally {
  await close();
}
