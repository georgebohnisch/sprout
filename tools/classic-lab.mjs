// Synthetic files and checks in the private, loopback-only QEMU guest.
import assert from 'node:assert/strict';
import {appVersion,checkCatalog} from './classic-release.mjs';
import {readFileSync,writeFileSync} from 'node:fs';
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
  assert.equal(client.getServerVersion().version,appVersion);
  checkCatalog((await client.listTools()).tools);
  assert.equal(await call('ping'),'pong');
  const action=process.argv[2];
  if(action==='install'){
    const path=folder+':Classic MCP';
    await call('create_folder',{path:folder});
    await call('copy_file',{source:'MCP TLS:Classic MCP',destination:path});
    const app=readFileSync('scratch/classic/ClassicMCP.bin');
    const rows=await call('search_files',{path:folder+':',name:'Classic MCP',creator:'McPk',file_type:'APPL'});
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
      assert.match(file.path,/:Classic MCP Startup$/);
      assert.ok(file.resourceBytes>0 && file.dataBytes===0 && (file.finderFlags&0x8000));
    }
    console.log('PASS Startup Items alias',action);
  }else if(action==='auto-on'||action==='auto-off'){
    const page=await call('get_window_controls',{owner:'Classic MCP',title:'Preferences'});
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
  }else if(action==='status'||action==='preferences'){
    // Only capture the selected window, in the test guest's anonymous HTTP mode.
    assert.equal(modeOptions(true).mode,'http');
    assert.equal(port,'19862');
    const prefs=action==='preferences';
    const title=prefs?'Preferences':'Classic MCP';
    const front=await call('get_window_controls',{owner:'Classic MCP',title});
    assert.ok(front.matched && front.title===title);
    const bounds=prefs?{x:94,y:36,width:439,height:417}:{x:10,y:32,width:333,height:115};
    const result=await client.callTool({name:'screenshot',arguments:bounds});
    const image=result.content[0];
    assert.equal(image.mimeType,'image/png');
    const png=Buffer.from(image.data,'base64');
    assert.equal(png.readUInt32BE(16),bounds.width);
    assert.equal(png.readUInt32BE(20),bounds.height);
    writeFileSync('scratch/classic/guest-'+action+'.png',png);
    console.log('PASS synthetic guest window',title,bounds.width,bounds.height);
  }else throw new Error('Expected install, on, off, auto-on, auto-off, url, status or preferences');
}finally{await close();}
