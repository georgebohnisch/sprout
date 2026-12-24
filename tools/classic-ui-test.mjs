// Disposable lab only. Start after pressing Start Server with Server Status in front.
import {connect} from './classic-client.mjs';
import {profile} from './classic-profile.mjs';
import {setTimeout as pause} from 'node:timers/promises';
import assert from 'node:assert/strict';
const exchanges=[];
const {client,close}=await connect(profile(true),'127.0.0.1',true,undefined,
  record=>exchanges.push(record));
const successes=new Set();
const call=async (name,args={},error=false)=>{
  const r=await client.callTool({name,arguments:args});
  assert.equal(!!r.isError,error,name);
  if(!error)successes.add(name);
  return r.structuredContent??(r.content[0].text??r.content[0]);
};
try{
  const {tools}=await client.listTools();
  assert.equal(tools.length,46);
  assert.ok(tools.every(t=>!t.name.startsWith('classic_mac_')));
  const status='Classic MCP', history='Request Log';
  const controls=async title=>{
    const page=await call('get_window_controls',{owner:'Classic MCP',title});
    assert.ok(page.matched && page.title===title);
    assert.ok(page.bounds.right<=640 && page.bounds.bottom<=480);
    return page.controls;
  };
  const click=async (buttons,label)=>{
    const b=buttons.find(c=>c.type==='button' && c.label===label && c.visible && c.enabled);
    assert.ok(b,'Missing button '+label);
    const {left,top,right,bottom}=b.bounds;
    await call('click',{x:(left+right)>>1,y:(top+bottom)>>1});
    await pause(360);
  };
  const verifyMenus=async()=>{
    const menus=(await call('list_menus')).trim().split(/\r?\n/);
    assert.deepEqual(menus.slice(0,4),['Apple','File','Edit','Window']);
    assert.ok(menus.includes('Help'));
    assert.match(await call('get_menu_items',{menu:'Apple'}),/^About Classic MCP/);
  };
  await verifyMenus();
  let buttons=await controls(status);
  assert.ok(buttons.some(b=>b.label==='Stop Server'));
  assert.ok(!buttons.some(b=>b.label==='Copy URL' || b.label?.startsWith('Preferences') || b.type==='editText'));
  assert.equal(buttons.filter(b=>b.type==='button').length,2);
  assert.match(await call('get_menu_items',{menu:'Edit'}),/Preferences/);
  if(buttons.some(b=>b.label==='Hide Log'))await click(buttons,'Hide Log');
  assert.ok(!(await call('list_windows')).includes(history));
  assert.equal(await call('ping'),'pong');
  const mark=exchanges.length;
  await click(await controls(status),'Show Log');
  await controls(status);
  const observed=exchanges.slice(mark);
  assert.deepEqual(observed.map(r=>r.tool),['get_window_controls','click','get_window_controls']);
  assert.equal(observed[1].connection,'close');
  assert.equal(observed[2].reused,false);
  assert.ok((await call('list_windows')).includes(history));
  console.log('PASS exactly one click, fresh connection for controls, resulting log visible');
  assert.ok((await controls(status)).some(b=>b.label==='Hide Log'));
  console.log('PASS compact status, Hide / Show Log and serving with the log closed');
  const heap=s=>Number(s.match(/free heap (\d+) KiB/)[1]);
  const before=await call('heartbeat');
  assert.ok(before.includes('Front: Classic MCP'));
  for(let i=0;i<144;i++)assert.equal(await call('ping'),'pong');
  const after=await call('heartbeat');
  console.log('PASS 144 pings across connection renewals, reported heap KiB',heap(before),'->',heap(after));
  assert.match(after,/Screen \d+x\d+ at/);
  const secret='Disposable-clipboard-fixture';
  await call('set_clipboard',{text:secret});
  assert.equal(await call('get_clipboard'),secret);
  assert.ok((await call('wait_for_window',{owner:'Classic MCP',title:status,timeout_ms:500})).matched);
  assert.ok((await call('wait_for_dialog',{title:'Disposable missing dialog',timeout_ms:300},true)).timedOut);
  await controls(status);
  assert.match(await call('get_about'),/Mac OS 9/);
  const image=await call('screenshot',{x:10,y:32,width:460,height:355});
  assert.equal(image.mimeType,'image/png');
  const png=Buffer.from(image.data,'base64');
  assert.equal(png.readUInt32BE(16),460);
  assert.equal(png.readUInt32BE(20),355);
  console.log('PASS synthetic clipboard, window controls, dialog timeout and guest PNG');
  if(process.argv.includes('--scripting'))await scripting();
  if(process.argv.includes('--inventory'))await inventory();
  if(process.argv.includes('--workflow')){
    await workflow();
    await verifyMenus();
    console.log('PASS native Apple and system Help menus before and after changing foreground apps');
    assert.deepEqual(tools.map(t=>t.name).filter(name=>!successes.has(name)),[]);
    console.log('PASS all '+successes.size+' tools on the active guest');
  }
}finally{await close();}


// The English OS 9.2.1 lab has a known set of extensions, panels, additions
// and suitcases. Check actual catalog names independently of the new routes.
async function inventory(){
  const root='Untitled:System Folder:';
  async function listing(path){
    const lines=[];
    let offset=0;
    do{
      const page=(await call('list_folder',{path,offset})).trimEnd().split(/\r?\n/);
      const next=page.at(-1).match(/^Next offset: (\d+)/);
      if(next)page.pop();
      lines.push(...page.filter(Boolean));
      if(!next)break;
      assert.ok(Number(next[1])>offset && Number(next[1])<1024);
      offset=Number(next[1]);
    }while(true);
    return lines;
  }
  async function walk(tool,detailed){
    const items=[];
    let total;
    do{
      const args=items.length?{offset:items.length}:{};
      if(detailed)args.detailed=true;
      const page=await call(tool,args);
      total??=page.total;
      assert.ok(total>0 && total<1024);
      assert.equal(page.total,total);
      assert.equal(page.offset,items.length);
      assert.equal(page.items.length,Math.min(32,total-items.length));
      items.push(...page.items);
      assert.equal(page.nextOffset,items.length<total?items.length:null);
    }while(items.length<total);
    return items;
  }
  const heap=async()=>Number((await call('heartbeat')).match(/free heap (\d+) KiB/)[1]);
  const folders=await listing(root);
  const before=await heap();
  for(const [tool,folder,name,type] of [
    ['list_extensions','Extensions','AppleScript','thng'],
    ['list_control_panels','Control Panels','TCP/IP','cdev'],
    ['list_scripting_additions','Scripting Additions','Standard Additions','osax'],
    ['list_fonts','Fonts','Geneva','FFIL']
  ]){
    const font=tool==='list_fonts';
    const brief=await walk(tool,false), full=await walk(tool,true);
    assert.deepEqual(brief,full.map(r=>font?{name:r.name,registered:true}:{name:r.name,enabled:r.enabled}));
    const sample=full.find(r=>r.name===name);
    assert.ok(sample && sample.version && !sample.alias);
    assert.equal(sample.file_type,type);
    assert.ok(sample.path.endsWith(':'+folder+':'+name));
    assert.ok(sample.resourceBytes>0 && sample.sizeBytes===sample.dataBytes+sample.resourceBytes);
    const query={name:name.toLowerCase(),limit:1};
    assert.deepEqual(await call(tool,{...query,detailed:true}),{total:1,offset:0,nextOffset:null,items:[sample]});
    assert.deepEqual((await call(tool,{...query,detailed:false})).items,[brief.find(r=>r.name===name)]);
    assert.deepEqual(await call(tool,{...query,offset:1}),{total:1,offset:1,nextOffset:null,items:[]});
    assert.deepEqual(await call(tool,{name:'Missing MCP item'}),{total:0,offset:0,nextOffset:null,items:[]});
    for(const args of [{name:''},{detailed:'yes'}])
      await assert.rejects(client.callTool({name:tool,arguments:args}),{code:-32602});
    if(font){
      assert.ok(sample.familyId===3 && sample.bitmap && sample.outline && sample.instances>1);
      const ornaments=full.find(r=>r.name==='Hoefler Text Ornaments');
      assert.ok(ornaments.path.endsWith(':Fonts:Hoefler Text'));
      assert.equal(ornaments.path,full.find(r=>r.name==='Hoefler Text').path);
    }else{
      const files=(await listing(root+folder+':')).filter(l=>!l.endsWith('\tfolder')).map(l=>l.split('\t')[0]);
      assert.deepEqual(full.filter(r=>r.enabled).map(r=>r.name).sort(),files.sort());
      assert.equal(sample.loaded,null);
      if(tool==='list_extensions')assert.ok(full.some(r=>r.loaded===true));
    }
    console.log('PASS inventory',tool,full.length,'items, paging, match, metadata, missing and invalid inputs');
  }
  const after=await heap();
  assert.ok(after>=before-16,'Unexpected heap loss during inventory');
  assert.deepEqual(await listing(root),folders,'Inventory must not create missing System folders');
  // Only write inert text in disabled folders on this disposable guest.
  for(const [tool,folder] of [['list_extensions','Extensions'],['list_control_panels','Control Panels']]){
    const disabled=folder+' (Disabled)', path=root+disabled;
    if(!folders.includes(disabled+':\tfolder'))await call('create_folder',{path});
    const name='MCP Café "'+Date.now().toString(36)+'"', text='Inert test document';
    await call('write_text',{path:path+':'+name,text});
    const result=await call(tool,{name:name.toLowerCase(),detailed:true});
    assert.equal(result.total,1);
    const [row]=result.items;
    assert.ok(row.name===name && row.path.endsWith(':'+disabled+':'+name));
    assert.equal(row.enabled,false);
    assert.equal(row.loaded,null);
    assert.equal(row.version,null);
    assert.equal(row.sizeBytes,text.length);
    assert.equal(row.resourceBytes,0);
    assert.equal((await call(tool,{name:name.replace('é','e')})).total,0);
  }
  console.log('PASS inventory disabled fixtures, Mac Roman, no resource fork, heap KiB',before,'->',after);
}

// English Mac OS 9.2.1 fixture. Scripts use synthetic values and a read-only
// Finder version query. No Script Editor, source file or helper is involved.
async function scripting() {
  const run=(source,timeout_ms,error=false)=>call('execute_applescript',{source,timeout_ms},error);
  const dictionary=(args,error=false)=>call('get_script_dictionary',args,error);
  assert.deepEqual(await run('return 6 * 7'),{result:'42'});
  assert.equal(exchanges.at(-1).connection,'close');
  assert.deepEqual(await run('-- no value'),{result:null});
  assert.equal((await run('return {"Café", 3, true}')).result,'{"Café", 3, true}');
  assert.equal((await run('tell application "Finder" to get version')).result,'"9.2"');
  const heap=async()=>Number((await call('heartbeat')).match(/free heap (\d+) KiB/)[1]);
  const before=await heap();
  const syntax=await run('return 1 +',3000,true);
  assert.deepEqual(syntax,{stage:'compile',errorNumber:-2741,timedOut:false,
    message:'Expected expression but found end of script.'});
  const failure=await run('error "Synthetic failure" number -1234',3000,true);
  assert.deepEqual(failure,{stage:'runtime',errorNumber:-1234,timedOut:false,message:'Synthetic failure'});
  const loop='repeat 1000000 times\nset x to 123\nend repeat\nreturn 0';
  const timeout=await run(loop,250,true);
  assert.ok(timeout.timedOut && timeout.stage==='timeout' && timeout.errorNumber===-1712);
  assert.equal((await run('return 7'.padEnd(8192))).result,'7');
  const large='set s to "abcdefgh"\nrepeat 11 times\nset s to s & s\nend repeat\nreturn s';
  assert.match(await run(large,3000,true),/exceeds 8192/);
  assert.equal(await call('ping'),'pong');
  console.log('PASS native script, no value, Mac Roman list, Finder event, compile/runtime errors, timeout, sizes and recovery');

  const path='Untitled:System Folder:Finder';
  const a=await dictionary({app:'Finder',limit:64});
  const b=await dictionary({path,offset:a.nextOffset,limit:64});
  assert.equal(a.total,120);
  assert.equal(a.nextOffset,64);
  assert.equal(b.nextOffset,null);
  const entries=[...a.entries,...b.entries];
  assert.equal(entries.length,a.total);
  assert.equal(entries.filter(e=>e.kind==='command').length,26);
  assert.ok(entries.some(e=>e.name==='open' && e.code==='odoc' && e.eventClass==='aevt'
                    && e.parameters.includes('using')));
  assert.ok(entries.some(e=>e.kind==='class' && e.name==='file' && e.properties.includes('creator type')));
  assert.deepEqual((await dictionary({path,offset:a.total})).entries,[]);
  assert.match(await dictionary({app:'Classic MCP'},true),/No static AppleScript dictionary/);
  assert.match(await dictionary({app:'Absent Script Fixture'},true),/not running/);
  assert.match(await dictionary({path:'Untitled:Absent Script Fixture'},true),/-43/);
  const raw=await client.callTool({name:'get_script_dictionary',arguments:{path,limit:1}});
  assert.match(raw.content[0].text,/Command open .*Parameters: using/);
  for(let i=0;i<4;i++) {
    assert.equal((await run('return 5 + 6')).result,'11');
    assert.equal((await dictionary({path,limit:1})).entries.length,1);
  }
  const after=await heap();
  assert.ok(after>=before-16,'Unexpected loss of guest heap after script and resource cleanup');
  console.log('PASS Finder 26 commands / 94 classes, path and process, text, paging, absent app and aete, heap KiB',before,'->',after);
}

// Only the restricted Classic MCP snapshot has this disposable profile. Leave
// files inside the overlay, which QEMU discards on exit.
async function workflow(){
  await scripting();
  await inventory();
  const editor='SimpleText';
  assert.match(await call('list_targets'),/local: pong/);
  const disks=await call('get_volumes');
  assert.match(disks,/untitled:/i);
  const mounted=await call('wait_for_volume',{name:'UNTITLED:',timeout_ms:0});
  assert.ok(mounted.matched && mounted.state==='mounted' && mounted.path.toLowerCase()==='untitled:');
  const label='Unmøunted "Disc"'.padEnd(31,'x');
  const gone=await call('wait_for_volume',{name:label+':',state:'unmounted',timeout_ms:0});
  assert.ok(gone.matched && gone.state==='unmounted' && gone.name===label && gone.path===null);
  const previous_names=disks.trimEnd().split(/\r?\n/).map(line=>line.split(':\t')[0]);
  while(previous_names.length<128)previous_names.push('Previous '+previous_names.length);
  assert.ok((await call('wait_for_volume',{previous_names,timeout_ms:0},true)).timedOut);
  const timeout=await call('wait_for_volume',{name:'Untitled',state:'unmounted',timeout_ms:100},true);
  assert.ok(!timeout.matched && timeout.timedOut);
  console.log('PASS volume states, 31-character Mac Roman label, 128-name baseline and timeout');
  assert.ok(!(await call('list_processes')).includes(editor),'Begin with SimpleText closed');
  const network=await call('get_network_info',{target:'local'});
  assert.equal(network.ipAddress,'10.0.2.15');
  assert.equal(network.dhcpEnabled,true);
  const info=await call('get_system_info');
  assert.ok(info.displays.some(d=>d.main && d.width>=640 && d.height>=480));
  const dir='Untitled:Log Test '+Date.now().toString(36);
  const leaf='Log Test.txt', file=dir+':'+leaf;
  const text='Classic MCP sample', changed='Tool names only';
  await call('create_folder',{path:dir});
  await call('write_text',{path:file,text});
  await call('write_text',{path:file,text:'No overwrite'},true);
  assert.equal(await call('read_text',{path:file}),text);
  assert.ok((await call('list_folder',{path:dir+':'})).includes(leaf));
  const front=async name=>{
    for(let i=0;i<15;i++){
      await pause(250);
      if((await call('heartbeat')).includes('Front: '+name+','))return;
    }
    assert.fail('Expected '+name+' in front');
  };
  const key=async (key,modifiers='cmd')=>{
    await call('key_press',{key,modifiers});
    await pause(350);
  };
  await call('launch_app',{creator:'ttxt'});
  await front(editor);
  await call('send_appleevent',{app:editor,event:'oapp'});
  await call('open_document',{app:editor,path:file});
  await front(editor);
  const page=await call('wait_for_window',{owner:editor,title:leaf,timeout_ms:3000});
  assert.ok(page.matched && (await call('get_front_window')).includes(leaf));
  assert.match(await call('list_menus'),/Edit/);
  assert.match(await call('get_menu_items',{menu:'Edit'}),/Select All/);
  // Same SDK connection, no client sleeps or retries between activating an
  // app and observing its foreground window and menus. Re-select each app.
  for(let round=0;round<3;round++) {
    for(const name of ['Finder','Finder',editor,editor]){
      assert.equal(await call('activate_app',{name}),'OK');
      const win=await call('get_front_window');
      assert.equal(win.split('\n')[0],'Front application: '+name);
      const menus=(await call('list_menus')).split('\n');
      assert.equal(menus.includes('Special'),name==='Finder');
      if(name===editor)assert.ok(win.includes(leaf));
    }
  }
  assert.match(await call('activate_app',{name:'No such app 042'},true),/not running.*-600/);
  assert.ok((await call('get_front_window')).includes(leaf));
  await call('activate_app',{name:'Finder'});
  assert.match(await call('get_menu_items',{menu:'Special'}),/Restart/);
  assert.match(await call('click',{x:220,y:10},true),/menu_select or key_press/);
  assert.equal(await call('ping'),'pong');
  await call('activate_app',{name:editor});
  assert.ok((await call('get_front_window')).includes(leaf));
  await call('menu_select',{menu:'Edit',item:'Select All'});
  await key('c');
  assert.equal(await call('get_clipboard'),text);
  console.log('PASS 12 immediate foreground and menu checks, missing app, menu bar guard, shortcut and clipboard');
  const x=page.bounds.left+20,y=page.bounds.top+32;
  await call('mouse_move',{x,y});
  await call('click',{x,y});
  assert.equal(exchanges.at(-1).connection,'close');
  const tile=await call('screenshot',{x,y,width:16,height:16});
  assert.equal(tile.mimeType,'image/png');
  assert.equal(exchanges.at(-1).reused,false);
  await call('mouse_drag',{x1:x,y1:y,x2:x+44,y2:y});
  await front(editor);
  assert.ok((await call('get_front_window')).includes(leaf));
  await call('menu_select',{menu:'Edit',item:'Select All'});
  await key('c');
  assert.equal(await call('get_clipboard'),text);
  await call('type_text',{text:changed});
  await key('s');
  assert.equal((await call('read_text',{path:file})).trim(),changed);
  await key('f');
  const dialog=await call('wait_for_dialog',{owner:editor,timeout_ms:2000});
  assert.ok(dialog.matched);
  assert.ok((await call('get_window_controls',{owner:editor})).controls.length>0);
  await key('escape','');
  await front(editor);
  assert.ok((await call('get_front_window')).includes(leaf));
  // A successful send can still leave an unsaved document waiting for input.
  await call('menu_select',{menu:'Edit',item:'Select All'});
  await pause(350);
  await call('type_text',{text:'Unsaved example'});
  await pause(350);
  const quit=async()=>assert.match(await call('quit_app',{name:editor}),/^Quit request sent/);
  await quit();
  assert.ok((await call('wait_for_dialog',{owner:editor,timeout_ms:3000})).matched);
  assert.ok((await call('list_processes')).includes(editor));
  await key('escape','');
  await front(editor);
  assert.ok((await call('get_front_window')).includes(leaf));
  await key('s');
  assert.equal((await call('read_text',{path:file})).trim(),'Unsaved example');
  await quit();
  await pause(600);
  assert.ok(!(await call('list_processes')).includes(editor));
  await call('activate_app',{name:'Classic MCP'});
  await front('Classic MCP');
  console.log('PASS serving in the background, editor launch, input, menus, modal quit prompt, cancel, save and verified exit');
  const folder=dir+':Copies', clone=folder+':'+leaf;
  const filename='sample.bin';
  const get=async path=>{
    const r=await call('download_file',{filename,path});
    assert.ok(r.macbinary && r.eof);
    const data=Buffer.from(r.data,'base64');
    assert.equal(data.readUInt32BE(83),changed.length);
    assert.ok(data.readUInt32BE(87)>0);
    return data;
  };
  const initial=await get(file);
  await call('create_folder',{path:folder});
  await call('copy_file',{source:file,destination:clone});
  await call('copy_file',{source:file,destination:clone},true);
  assert.deepEqual(await get(clone),initial);
  const newName='Moved.txt';
  await call('rename_file',{source:clone,new_name:newName});
  await call('move_file',{source:folder+':'+newName,destination:dir+':'+newName});
  const matches=await call('search_files',{path:dir,name:newName});
  assert.equal(matches.files.length,1);
  assert.equal(matches.files[0].resourceBytes,initial.readUInt32BE(87));
  await call('upload_file',{filename,path:clone,data:initial.toString('base64')});
  assert.deepEqual(await get(clone),initial);
  console.log('PASS no-overwrite, copy, rename, move, search and byte-identical two-fork MacBinary round trip');
  const path=folder+':Chunks', bytes=Buffer.alloc(65539);
  for(let i=0;i<bytes.length;i++)bytes[i]=i%251;
  const common={filename:'test.dat',path,macbinary:false};
  const send=async(offset,error=false)=>call('upload_file',{...common,offset,total:bytes.length,
    data:bytes.subarray(offset,offset+32768).toString('base64')},error);
  assert.equal((await send(0)).nextOffset,32768);
  assert.match(await send(32769,true),/offset/);
  assert.ok(!(await call('list_folder',{path:folder+':'})).includes('Chunks'));
  assert.equal((await send(32768)).nextOffset,65536);
  assert.ok((await send(65536)).eof);
  for(const offset of [0,32768,65536]){
    const chunk=await call('download_file',{...common,offset,length:32768});
    assert.deepEqual(Buffer.from(chunk.data,'base64'),bytes.subarray(offset,offset+32768));
    assert.equal(chunk.nextOffset,Math.min(offset+32768,bytes.length));
  }
  console.log('PASS three-chunk 65,539-byte transfer, offset rejection and unpublished partial file');
}
