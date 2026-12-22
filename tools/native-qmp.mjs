// Minimal QMP test driver for the one private VM. Never used to serve MCP.
import net from 'node:net';
import {once} from 'node:events';
import assert from 'node:assert/strict';
import {createInterface} from 'node:readline';
import {setTimeout as pause} from 'node:timers/promises';
import {fileURLToPath} from 'node:url';

const bench = process.env.NATIVE_BENCH === '1';
const dir = bench ? 'bench' : 'native';
const socket = net.createConnection(fileURLToPath(new URL('../scratch/' + dir + '/lab.sock', import.meta.url)));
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
async function quitWhileReading() {
  const peer = net.createConnection({host:'127.0.0.1', port:19861});
  let error, bytes = 0;
  peer.on('error', err => { error = err; });
  peer.on('data', data => { bytes += data.length; });
  const closed = new Promise(resolve => peer.once('close', () => resolve(true)));
  try {
    await once(peer,'connect');
    peer.write('POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:19861\r\n');
    await pause(450);
    assert.ok(!peer.destroyed, 'Start the demo first');
    await key('meta_l','q');
    assert.ok(await Promise.race([closed, pause(1700, false, {ref:false})]), 'Still connected');
    if (error && error.code !== 'ECONNRESET') throw error;
    assert.equal(bytes, 0);
    console.log('PASS quit during partial request, connection closed without a reply');
  } finally {
    peer.destroy();
  }
}
try {
  if (!(await read()).QMP) throw new Error('No QMP greeting');
  await rpc('qmp_capabilities');
  for (const action of process.argv.slice(2)) {
    switch (action) {
      case 'status':
        console.log(await rpc('query-status'));
        console.log(await rpc('human-monitor-command',{'command-line':'info usernet'}));
        break;
      case 'screen':
        await pause(400);
        await rpc('screendump',{filename:dir + '/check.png',format:'png'});
        break;
      case 'return': await key('ret'); break;
      case 'close-windows': await key('meta_l','alt','w'); await pause(900); break;
      case 'select-cd':
        for (const c of ['m','c','p','spc','t']) await key(c);
        break;
      case 'open': await key('meta_l','o'); await pause(1000); break;
      case 'select-app':
        for (const c of 'nativelab') await key(c);
        break;
      case 'select-bench':
        assert.ok(bench);
        for (const c of 'toolbench') await key(c);
        break;
      case 'run-offline': assert.ok(bench); await key('r'); break;
      case 'quit-during-read': assert.ok(!bench); await quitWhileReading(); break;
      case 'quit-app': await key('meta_l','q'); await pause(900); break;
      case 'power-key': await key('power'); break;
      case 'quit-vm': await rpc('quit'); break;
      default: throw new Error('Unknown lab action '+action);
    }
  }
} finally {
  socket.destroy();
}
