// Minimal QMP test driver for the one private VM. Never used to serve MCP.
import net from 'node:net';
import {createInterface} from 'node:readline';
import {setTimeout as pause} from 'node:timers/promises';
import {fileURLToPath} from 'node:url';

const socket = net.createConnection(fileURLToPath(new URL('../scratch/native/lab.sock', import.meta.url)));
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
        await rpc('screendump',{filename:'native/check.png',format:'png'});
        break;
      case 'return': await key('ret'); break;
      case 'close-windows': await key('meta_l','alt','w'); await pause(900); break;
      case 'select-cd':
        for (const c of ['m','c','p','spc','t']) await key(c);
        break;
      case 'open': await key('meta_l','o'); await pause(1000); break;
      case 'select-all': await key('meta_l','a'); break;
      case 'quit-app': await key('meta_l','q'); await pause(900); break;
      case 'quit-vm': await rpc('quit'); break;
      default: throw new Error('Unknown lab action '+action);
    }
  }
} finally {
  socket.destroy();
}
