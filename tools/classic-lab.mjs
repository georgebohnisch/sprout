// Synthetic files and checks in the private, loopback-only QEMU guest.
import assert from 'node:assert/strict';
import {appVersion,checkCatalog} from './classic-release.mjs';
import {readFileSync,writeFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {connect,modeOptions} from './classic-client.mjs';
import {labProfile,port,hostname} from './classic-profile.mjs';

const {client,close}=await connect(labProfile(),'127.0.0.1',true);
async function call(name, args={}) {
  const r=await client.callTool({name,arguments:args});
  assert.ok(!r.isError,name);
  return r.structuredContent??r.content[0].text;
}
const folder='Untitled:Desktop Folder:MCPLab42';
try {
  const action=process.argv[2];
  const version=client.getServerVersion().version;
  if(action==='fixed-name'){
    // The lab script pins the exact earlier binaries by SHA-256.
    // The pre-hostname development build already reported 0.5.7.
    assert.ok(['0.5.5','0.5.6','0.5.7'].includes(version));
    assert.equal(modeOptions(true).mode,'https');
    assert.equal(hostname,'pink-mac.home.arpa');
  }else assert.equal(version,appVersion);
  checkCatalog((await client.listTools()).tools,version);
  assert.equal(await call('ping'),'pong');
  if(action==='fixed-name'){
    console.log('PASS',version,'opened the saved profile and served HTTPS with its original CA');
  }else if(action==='install'){
    const path=folder+':Sprout';
    await call('create_folder',{path:folder});
    await call('copy_file',{source:'MCP TLS:Sprout',destination:path});
    const app=readFileSync('scratch/classic/Sprout.bin');
    const rows=await call('search_files',{path:folder+':',name:'Sprout',creator:'McPk',file_type:'APPL'});
    assert.equal(rows.files.length,1);
    const file=rows.files[0];
    assert.ok(file.finderFlags&0x2000);
    assert.equal(file.dataBytes,app.readUInt32BE(83));
    assert.equal(file.resourceBytes,app.readUInt32BE(87));
    console.log('PASS copied application has both forks and the Finder bundle bit');
  }else if(action==='on'||action==='off'){
    const {files,truncated}=await call('search_files',{
      path:'Untitled:System Folder:Startup Items:',file_type:'adrp',creator:'McPk'});
    assert.ok(!truncated);
    assert.equal(files.length,action==='on'?1:0);
    if(files.length){
      const file=files[0];
      assert.match(file.path,/:Sprout Startup$/);
      assert.ok(file.resourceBytes>0 && file.dataBytes===0 && (file.finderFlags&0x8000));
    }
    console.log('PASS Startup Items alias',action);
  }else if(action==='auto-on'||action==='auto-off'){
    const page=await call('get_window_controls',{owner:'Sprout',title:'Preferences'});
    const box=page.controls.find(c=>c.type==='checkbox' && c.label==='Start server on launch');
    assert.ok(box?.visible && !box.enabled,'Startup options are read-only while serving');
    assert.equal(box.value,action==='auto-on'?1:0);
    // Position only. QMP clicks the real box locally after Stop Server.
    const {left,top,bottom}=box.bounds;
    await call('mouse_move',{x:left+6,y:(top+bottom)>>1});
    console.log('PASS Start server on launch',box.value?'on':'off','and locked while running');
  }else if(action==='url'){
    const expected=(modeOptions(true).encrypted?'https://'+hostname:'http://'+(process.argv[3]??'10.0.2.15'))+':'+port+'/mcp';
    assert.ok(await call('get_clipboard')===expected,'Status URL disagrees with the active listener');
    assert.ok(!(await call('list_windows')).includes('Request Log'));
    console.log('PASS copied URL matches port',port,'with log hidden');
  }else if(action==='update-link'){
    const latest=process.argv[3];
    const newer=!!latest && latest.localeCompare(appVersion,'en',{numeric:true})>0;
    const status=await call('get_window_controls',{owner:'Sprout',title:'Sprout'});
    assert.ok(status.matched);
    // The reported bounds include the title bar. Aim at the top line of content.
    const {right,bottom}=status.bounds;
    await call('click',{x:right-70,y:bottom-77});
    await new Promise(resolve=>setTimeout(resolve,360));
    assert.equal((await call('get_front_window')).includes('Preferences'),newer);
    if(newer){
      const {controls}=await call('get_window_controls',{owner:'Sprout',title:'Preferences'});
      for(const label of ['Check Now','Download','Copy Link'])
        assert.ok(controls.some(c=>c.visible && c.enabled && c.label?.startsWith(label)),label);
    }
    assert.equal(await call('ping'),'pong');
    console.log('PASS',newer?'notice opened Updates with the release ready':'ordinary counters ignore clicks');
  }else if(action==='updates-on'||action==='updates-off'){
    const {controls}=await call('get_window_controls',{owner:'Sprout',title:'Preferences'});
    const visible=label=>controls.find(c=>c.visible && c.label===label);
    const automatic=visible('Automatically check for updates');
    assert.ok(automatic?.enabled);
    assert.equal(automatic.value,action==='updates-on'?1:0);
    const {left,right,top,bottom}=visible('Copy Link').bounds;
    await call('click',{x:(left+right)>>1,y:(top+bottom)>>1});
    assert.equal(await call('get_clipboard'),'https://github.com/georgebohnisch/sprout/releases/latest');
    console.log('PASS',action,'and constant public release link');
  }else if(action==='release-ready'||action==='release-idle'){
    const until=Date.now()+26000;
    for(;;){
      const {controls}=await call('get_window_controls',{owner:'Sprout',title:'Preferences'});
      const download=controls.find(c=>c.visible && c.label?.startsWith('Download'));
      if(controls.some(c=>c.visible && c.label==='Check Now' && c.enabled)){
        assert.equal(download?.enabled,action==='release-ready','Unexpected availability of release asset');
        break;
      }
      assert.ok(Date.now()<until,'Release check timed out');
      await new Promise(resolve=>setTimeout(resolve,200));
    }
    console.log('PASS',action);
  }else if(action==='save-dialog'){
    const r=await client.callTool({name:'screenshot',arguments:{x:332,y:128,width:360,height:205}});
    assert.equal(r.content[0].mimeType,'image/png');
    writeFileSync('scratch/classic/guest-save.png',Buffer.from(r.content[0].data,'base64'));
    const busy=await client.callTool({name:'get_status',arguments:{}});
    assert.ok(busy.isError);
    assert.match(busy.content[0].text,/Mac OS is busy/);
    console.log('PASS native Save dialog keeps ping and screenshot available');
  }else if(action==='aim-replace'){
    // Only for the duplicate of the test suite's own verified download.
    await call('mouse_move',{x:568,y:263});
  }else if(action==='saved-release'||action==='no-release'){
    const [version,digest]=process.argv.slice(3);
    assert.match(version,/^\d+\.\d+\.\d+$/);
    const filename='Sprout-'+version+'.bin', path='Untitled:Desktop Folder:'+filename;
    let count=0;
    const until=Date.now()+305000;
    for(;;){
      const {controls}=await call('get_window_controls',{owner:'Sprout',title:'Preferences'});
      if(!controls.some(b=>b.visible && b.label==='Cancel Download'))break;
      assert.ok(Date.now()<until,'Download stalled');
      assert.equal(await call('ping'),'pong');
      count++;
      await new Promise(resolve=>setTimeout(resolve,150));
    }
    const info=await client.callTool({name:'get_file_info',arguments:{path}});
    if(action==='no-release'){
      assert.ok(info.isError);
      console.log('PASS no saved package');
    }else{
      assert.ok(!info.isError,'No package at '+path);
      assert.match(digest,/^[a-f0-9]{64}$/);
      const hash=createHash('sha256');
      let offset=0;
      for(;;){
        const chunk=await call('download_file',{path,filename,macbinary:false,offset,length:32768});
        const bytes=Buffer.from(chunk.data,'base64');
        offset+=bytes.length;
        hash.update(bytes);
        assert.equal(chunk.nextOffset,offset);
        if(chunk.eof)break;
        assert.ok(bytes.length && offset<128*1024*1024);
      }
      assert.equal(hash.digest('hex'),digest);
      console.log('PASS release SHA-256 verified after',offset,'bytes and',count,'concurrent pings');
    }
  }else if(action==='updates'){
    const prefs={owner:'Sprout',title:'Preferences'};
    const heap=async()=>Number((await call('get_status')).match(/free heap (\d+) KiB/)[1]);
    const controls=async()=>(await call('get_window_controls',prefs)).controls;
    const state=await controls();
    assert.ok(state.some(b=>b.visible && b.label==='Check Now' && b.enabled));
    const before=await heap();
    const check=state.find(b=>b.label==='Check Now' && b.visible);
    const {left,right,top,bottom}=check.bounds;
    await call('click',{x:(left+right)>>1,y:(top+bottom)>>1});
    let min=before,count=0,after,slowest=0;
    const deadline=Date.now()+30000;
    do{
      const start=Date.now();
      assert.equal(await call('ping'),'pong');
      slowest=Math.max(slowest,Date.now()-start);
      after=await heap();
      min=Math.min(after,min);
      count++;
      if((await controls()).some(b=>b.visible && b.label==='Check Now'))break;
      assert.ok(Date.now()<deadline,'Update request did not complete');
      await new Promise(resolve=>setTimeout(resolve,140));
    }while(true);
    after=await heap();
    assert.ok(after>=before-8,'Check did not release its working memory');
    console.log('Handled',count,'ping/status samples, max ping ms',slowest,'heap KiB',before,min,after);
  }else if(action==='aim'){
    // Position only. QMP delivers the actual clicks.
    const positions={reveal:[299,234],appearance:[141,39],blueberry:[267,102],restore:[86,385],download:[336,324],updates:[226,38]};
    const [x,y]=positions[process.argv[3]];
    const page=await call('get_window_controls',{owner:'Sprout',title:'Preferences'});
    assert.ok(page.matched);
    await call('mouse_move',{x:x+page.bounds.left,y:y+page.bounds.top});
  }else if(action==='icon'){
    const path=folder+':Sprout';
    const chosen=Number(process.argv[3]);
    const file=await call('get_file_info',{path});
    assert.equal(!!(file.finderFlags&0x400),chosen!==0,'Finder custom icon flag');
    assert.ok(file.finderFlags&0x2000);
    assert.equal(file.resourceBytes,readFileSync('scratch/classic/Sprout.bin').readUInt32BE(87));
    for(const resource_type of ['ICN#','icl4','icl8','ics#','ics4','ics8']){
      const read=async id=>(await call('get_resource',{path,resource_type,id,length:1024})).data;
      assert.equal(await read(-16455),await read(128+chosen),resource_type);
    }
    console.log('PASS Finder flags, unchanged fork size and all six active resources, choice',chosen);
  }else if(['status','preferences','appearance','update-window'].includes(action)){
    // Only capture the selected window, in the test guest's anonymous HTTP mode.
    assert.equal(modeOptions(true).mode,'http');
    assert.equal(port,'19862');
    const prefs=action!=='status';
    const title=prefs?'Preferences':'Sprout';
    const front=await call('get_window_controls',{owner:'Sprout',title});
    assert.ok(front.matched && front.title===title);
    if(prefs){
      const visible=label=>front.controls.some(c=>c.visible && c.label===label);
      assert.equal(visible('Restore Default'),action==='appearance');
      assert.equal(visible('Use HTTPS'),action==='preferences');
      assert.equal(visible('Check Now'),action==='update-window');
      const controls={
        'update-window':['Check Now','Copy Link'],
        appearance:['Restore Default','OK'],
        preferences:['Use HTTPS','Require bearer token']
      };
      for(const label of controls[action]){
        const control=front.controls.find(c=>c.visible && c.label===label);
        assert.equal(control?.enabled,action!=='preferences',label);
      }
      await call('mouse_move',{x:8,y:26});
    }
    const bounds=prefs?{x:94,y:36,width:439,height:417}:{x:10,y:32,width:333,height:115};
    const result=await client.callTool({name:'screenshot',arguments:bounds});
    const image=result.content[0];
    assert.equal(image.mimeType,'image/png');
    const png=Buffer.from(image.data,'base64');
    assert.equal(png.readUInt32BE(16),bounds.width);
    assert.equal(png.readUInt32BE(20),bounds.height);
    writeFileSync('scratch/classic/guest-'+action+'.png',png);
    console.log('PASS synthetic guest window',title,bounds.width,bounds.height);
  }else throw new Error('Unknown Sprout lab action');
}finally{await close();}
