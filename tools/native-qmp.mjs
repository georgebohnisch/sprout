// Minimal QMP test driver for the one private VM. Never used to serve MCP.
import net from 'node:net';
import {readFileSync, unlinkSync} from 'node:fs';
import {once} from 'node:events';
import assert from 'node:assert/strict';
import {createInterface} from 'node:readline';
import {setTimeout as pause} from 'node:timers/promises';
import {relative} from 'node:path';
import {fileURLToPath} from 'node:url';

const bench = process.env.NATIVE_BENCH === '1';
const secure = process.env.NATIVE_SECURE === '1';
const classic = process.env.NATIVE_CLASSIC === '1';
const dir = classic ? 'classic' : secure ? 'secure' : bench ? 'bench' : 'native';
// Keep the Unix socket path short even in a deeply nested scratch checkout.
const path = fileURLToPath(new URL('../scratch/' + dir + '/lab.sock', import.meta.url));
const socket = net.createConnection(relative(process.cwd(), path));
socket.setTimeout(12000, () => socket.destroy(new Error('QMP timeout')));
const replies = createInterface({input:socket})[Symbol.asyncIterator]();
async function read() {
  while (true) {
    const line = await replies.next();
    if (line.done) throw new Error('QMP closed');
    const value = JSON.parse(line.value);
    if (value.error) throw new Error(value.error.desc);
    if (!value.event) return value;
  }
}
async function rpc(execute, args={}) {
  socket.write(JSON.stringify({execute,arguments:args})+'\n');
  return (await read()).return;
}
async function key(...codes) {
  await rpc('send-key', {keys:codes.map(data=>({type:'qcode',data})), 'hold-time':70});
  await pause(170);
}
// Exercise the app's event pump during a partial read, before its 180-tick
// deadline. QEMU itself keeps the forwarding socket until quit-vm.
async function quitWhileReading(stopServer=false) {
  const peer = net.createConnection({host:'127.0.0.1', port:stopServer?19862:19861});
  let error, bytes = 0;
  peer.on('error', err => { error = err; });
  peer.on('data', data => { bytes += data.length; });
  const closed = new Promise(resolve => peer.once('close', () => resolve(true)));
  try {
    await once(peer,'connect');
    peer.write('POST /mcp HTTP/1.1\r\nHost: '+(stopServer?'10.0.2.15:19862':'127.0.0.1:19861')+'\r\n');
    await pause(450);
    assert.ok(!peer.destroyed, 'Start the demo first');
    await key('meta_l',stopServer?'l':'q');
    assert.ok(await Promise.race([closed, pause(1700, false, {ref:false})]), 'Still connected');
    if (error && error.code !== 'ECONNRESET') throw error;
    assert.equal(bytes, 0);
    console.log('PASS',stopServer?'stop':'quit','during partial request, connection closed without a reply');
  } finally {
    peer.destroy();
  }
}
try {
  if (!(await read()).QMP) throw new Error('No QMP greeting');
  await rpc('qmp_capabilities');
  for (const action of process.argv.slice(2)) {
    // Local mouse movement before the listener starts or while MenuSelect tracks.
    if(classic && /^menu-[xy]--?\d{1,3}$/.test(action)){
      const axis=action[5], delta=Number(action.slice(7));
      assert.ok(Math.abs(delta)<=240);
      for(let j=0;j<Math.abs(delta);j+=4){
        await rpc('input-send-event',{events:[{type:'rel',data:{axis,value:Math.sign(delta)*Math.min(4,Math.abs(delta)-j)}}]});
        await pause(26);
      }
      continue;
    }
    if (classic && /^host-[a-z0-9.-]{0,32}$/.test(action)) {
      await key('meta_l','p');
      await key('tab'); // Port to Host name, select the complete value
      if(action.length===5)await key('backspace');
      for(const ch of action.slice(5))await key(ch==='.'?'dot':ch==='-'?'minus':ch);
      continue;
    }
    if (classic && /^port-[0-9a-z]{0,7}$/.test(action)) {
      await key('meta_l','p'); // select the native Port field
      if(action.length===5)await key('backspace');
      for(const ch of action.slice(5))await key(ch);
      continue;
    }
    switch (action) {
      case 'stop-during-read':assert.ok(classic);await quitWhileReading(true);break;
      case 'click': case 'double-click':
        assert.ok(classic);
        for(let i=0;i<(action==='click'?1:2);i++){
          for(const down of [true,false]){
            await rpc('input-send-event',{events:[{type:'btn',data:{button:'left',down}}]});
            await pause(100);
          }
        }
        await pause(580);
        break;
      case 'next-page': assert.ok(classic);await key('right');await pause(200);break;
      case 'check-updates': assert.ok(classic);await key('meta_l','u');await pause(400);break;
      case 'save-desktop': assert.ok(classic);await key('meta_l','d');await pause(600);break;
      case 'toggle-updates': assert.ok(classic);await key('spc');await pause(300);break;
      case 'previous-page': assert.ok(classic);await key('left');await pause(200);break;
      case 'hold-mouse': case 'release-mouse':
        assert.ok(classic);
        await rpc('input-send-event',{events:[{type:'btn',data:{button:'left',down:action==='hold-mouse'}}]});
        await pause(380);
        break;
      case 'copy-url-shortcut': assert.ok(classic);await key('meta_l','c');await pause(650);break;
      case 'copy-detail': assert.ok(classic);await key('meta_l','a');await key('meta_l','c');break;
      case 'status':
        console.log(await rpc('query-status'));
        console.log(await rpc('human-monitor-command',{'command-line':'info usernet'}));
        if(classic)console.log(await rpc('human-monitor-command',{'command-line':'info network'}));
        break;
      case 'screen':
        await pause(400);
        await rpc('screendump',{filename:dir + '/check.png',format:'png'});
        break;
      case 'cycle-link': {
        // Drop the guest link for longer than the interface grace period.
        // Open Transport can retain its DHCP lease throughout. Host tests
        // separately force an interface query error and mask/address changes.
        assert.ok(classic);
        const network=await rpc('human-monitor-command',{'command-line':'info network'});
        assert.match(network,/lab:.*restrict=on/);
        const link=up=>rpc('set_link',{name:'lab',up});
        await link(false);
        try {await pause(6500);} finally {await link(true);}
        await pause(1500);
        break;
      }
      case 'check-token-mask': {
        // Fresh disposable profile only. Compare pixels without publishing a
        // screenshot or reading, printing or saving the draft bearer value.
        assert.ok(classic);
        const {createHash}=await import('node:crypto');
        const frame=async()=>{
          const filename=dir+'/mask-'+process.pid+'.ppm';
          const file=new URL('../scratch/'+filename,import.meta.url);
          await rpc('screendump',{filename,format:'ppm'});
          let data;
          try {data=readFileSync(file);} finally {unlinkSync(file);}
          const header=data.toString('ascii',0,48).match(/^P6\s+1024\s+768\s+255\s/);
          assert.ok(header);
          function hash(x,y,w,h) {
            const sum=createHash('sha256');
            for(let i=0;i<h;i++){
              const start=header[0].length+((y+i)*1024+x)*3;
              sum.update(data.subarray(start,start+3*w));
            }
            return sum.digest('hex');
          }
          const result={bar:hash(35,0,242,18),field:hash(124,262,200,16)};
          data.fill(0);
          return result;
        };
        const before=await frame();
        for(const down of [true,false]){
          await rpc('input-send-event',{events:[{type:'btn',data:{button:'left',down}}]});
          await pause(180);
        }
        assert.ok((await frame()).field!==before.field,'Show must reveal a draft token');
        await key('meta_l','tab');await pause(800);
        assert.ok((await frame()).bar!==before.bar,'Expected Finder in front');
        await key('meta_l','tab');await pause(800);
        const back=await frame();
        assert.ok(back.bar===before.bar,'Expected Sprout to resume');
        assert.ok(back.field===before.field,'Token should be masked again');
        console.log('PASS reveal, suspend to Finder and resume with token masked');
        break;
      }
      case 'wait-stopped': case 'wait-running': {
        // First launch can outlast Finder's Open delay. Observe the lamp at
        // the default window position without sending a second toggle.
        assert.ok(classic);
        const filename=dir+'/lamp-'+process.pid+'.ppm';
        const file=new URL('../scratch/'+filename,import.meta.url);
        const until=Date.now()+15000;
        for (;;) {
          await rpc('screendump',{filename,format:'ppm'});
          const frame=readFileSync(file);
          unlinkSync(file);
          const header=frame.toString('ascii',0,48).match(/^P6\s+(\d+)\s+(\d+)\s+255\s/);
          assert.ok(header,'Expected a PPM frame');
          const pos=header[0].length + (69*Number(header[1])+33)*3;
          const [r,g,b]=frame.subarray(pos,pos+3);
          if(action==='wait-stopped' ? r>180 && g<60 && b<60 : r<40 && g>140 && b<90)break;
          assert.ok(Date.now()<until,'Server Status did not reach '+action.slice(5));
          await pause(300);
        }
        break;
      }
      case 'return': await key('ret'); break;
      case 'close-windows': await key('meta_l','alt','w'); await pause(900); break;
      case 'select-cd':
        for (const c of ['m','c','p','spc','t']) await key(c);
        break;
      case 'open': await key('meta_l','o'); await pause(1000); break;
      case 'select-app':
        for (const c of 'nativelab') await key(c);
        break;
      case 'select-upgrade-folder':
        assert.ok(classic);
        for(const c of 'mcplab42')await key(c);
        break;
      case 'select-sprout': case 'select-earlier':
        assert.ok(classic);
        for (const c of action==='select-sprout'?'sprout':'earlier') await key(c);
        break;
      case 'about': case 'replace-certificate': case 'command-s':
        assert.ok(classic);
        await key('meta_l',{'about':'i','replace-certificate':'r','command-s':'s'}[action]);
        await pause(450);break;
      case 'export-certificate': assert.ok(classic);await key('meta_l','e');await pause(700);break;
      case 'preferences': case 'toggle-startup': case 'close-preferences':
        assert.ok(classic);
        if(action==='preferences')await key('meta_l','comma');
        if(action==='toggle-startup')await key('spc');
        if(action==='close-preferences')await key('ret');
        break;
      case 'status-window': case 'show-log': case 'close-log': case 'clear-log':
        assert.ok(classic);
        await key('meta_l',{'status-window':'1','show-log':'2','close-log':'w','clear-log':'k'}[action]);
        break;
      case 'oldest': case 'newest':
        assert.ok(classic);
        await key(action==='oldest'?'home':'end');
        break;
      case 'toggle-https':case 'toggle-bearer':case 'stop-server':case 'new-token':
        assert.ok(classic);
        await key('meta_l',{'toggle-https':'t','toggle-bearer':'b','stop-server':'l','new-token':'g'}[action]);
        await pause(650);break;
      case 'toggle-server':
        assert.ok(classic);
        await key('meta_l','l');
        await pause(1000);
        break;
      case 'choose-simpletext':
        assert.ok(classic);for(const c of 'simple')await key(c);
        await key('ret');await pause(1600);break;
      case 'sample-text':assert.ok(classic);for(const c of 'example')await key(c);break;
      case 'cancel-preferences':assert.ok(classic);await key('esc');break;
      case 'set-token': {
        assert.ok(classic);
        const {labProfile,readPrivate}=await import('./classic-profile.mjs');
        const {randomBytes}=await import('node:crypto');
        const {writeFileSync}=await import('node:fs');
        const {join}=await import('node:path');
        const dir=labProfile();
        let value;
        try{value=readPrivate(dir,'fixture.key').toString();}
        catch(e){
          if(e.code!=='ENOENT')throw e;
          value=randomBytes(16).toString('hex');
          writeFileSync(join(dir,'fixture.key'),value,{flag:'wx',mode:0o600});
        }
        await key('tab');
        for(const digit of value) {
          await rpc('send-key',{keys:[{type:'qcode',data:digit}],'hold-time':45});
          await pause(100);
        }
        await key('ret');await pause(1400);
        break;
      }
      case 'select-secure':
        assert.ok(secure);
        for (const c of 'securemac') await key(c);
        break;
      case 'allow':
        assert.ok(secure);
        assert.ok((await rpc('query-block')).some(b => b.device === 'keys' && !b.inserted),
          'Detach the temporary key disc before approval');
        await key('a');
        await pause(900);
        break;
      case 'detach-keys': {
        assert.ok(secure);
        const keys = async () => (await rpc('query-block')).find(b => b.device === 'keys');
        const b = await keys();
        assert.ok(b?.tray_open && !b.locked && b.inserted, 'Wait for guest ejection');
        await rpc('blockdev-remove-medium', {id:b.qdev});
        assert.ok(!(await keys()).inserted);
        const live = new URL('../scratch/secure/live', import.meta.url);
        const run = readFileSync(live,'utf8').trim();
        assert.match(run, /^run-[a-zA-Z0-9]{8}$/);
        unlinkSync(new URL(run+'/private.iso', live));
        console.log('PASS key medium removed from QEMU and unlinked');
        break;
      }
      case 'fixture-select': case 'fixture-eject': case 'fixture-load': case 'fixture-status': {
        assert.ok(classic);
        const {labProfile}=await import('./classic-profile.mjs');
        const file=labProfile()+'/fixture.iso';
        const drive=(await rpc('query-block')).find(b=>b.device==='fixture');
        assert.ok(drive?.removable && drive.qdev,'Require the volume test guest');
        if(drive.inserted){
          // -snapshot also wraps the read-only CD on some QEMU versions.
          const image=drive.inserted.file;
          const source=image.startsWith('json:')?JSON.parse(image.slice(5)).backing?.file?.filename:image;
          assert.ok(drive.inserted.ro && source===file);
        }
        if(action==='fixture-status'){
          console.log('Fixture CD',drive.inserted?'loaded':'empty',drive.tray_open?'open':'closed');
        }else if(action==='fixture-load'){
          assert.ok(drive.tray_open && !drive.locked,'Wait for Finder to put away the CD');
          if(drive.inserted)await rpc('blockdev-close-tray',{id:drive.qdev});
          else await rpc('blockdev-change-medium',{id:drive.qdev,filename:file,format:'raw',
            'read-only-mode':'read-only'});
        }else{
          assert.ok(drive.inserted && !drive.tray_open);
          if(action==='fixture-select'){
            for(const c of 'volume')await key(c);
          }else await key('meta_l','y'); // Finder: Put Away
        }
        break;
      }
      case 'media':
        for (const b of await rpc('query-block')) console.log(b.device, b.inserted?'present':'empty');
        break;
      case 'select-bench':
        assert.ok(bench);
        for (const c of 'toolbench') await key(c);
        break;
      case 'run-offline': assert.ok(bench); await key('r'); break;
      case 'quit-during-read': assert.ok(!bench && !secure); await quitWhileReading(); break;
      case 'quit-app': await key('meta_l','q'); await pause(900); break;
      case 'power-key':
        await key('power');
        // Finder can still be drawing its shutdown dialog when Return arrives.
        if(classic)await pause(2000);
        break;
      case 'quit-vm': await rpc('quit'); break;
      default: throw new Error('Unknown lab action '+action);
    }
  }
} finally {
  socket.destroy();
}
