// The application, Finder version resource and package use the same release.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';

const header = readFileSync(new URL('../native/classic/version.h', import.meta.url), 'utf8');
const version = header.match(/^#define CLASSIC_VERSION "(\d+\.\d+\.\d+)"$/m);
if (!version) throw new Error('Invalid CLASSIC_VERSION in version.h');
export const appVersion = version[1];
export const packageName = `ClassicMCP-${appVersion}.bin`;

// Compare actual discovery to the documented short names. Older apps can
// still receive a connectivity check before the operator updates them.
export function checkCatalog(tools, serverVersion = appVersion) {
  const names = tools.map(tool => tool.name).sort();
  assert.equal(new Set(names).size, names.length, 'Duplicate tool name');
  assert.ok(names.includes('ping'));
  assert.ok(names.every(name => !name.startsWith('classic_mac_')), 'Old catalog. Update and reconnect.');
  if (serverVersion === appVersion) {
    const readme = readFileSync(new URL('../README.md', import.meta.url), 'utf8');
    const documented = [...readme.matchAll(/^\| `([a-z_]+)` \|/gm)].map(row => row[1]);
    assert.deepEqual(names, documented.sort(), 'README vs tools/list');
  }
}

// MacBinary uses CRC-16/XMODEM over header bytes 0...123.
export function headerCRC(bytes) {
  let crc=0;
  for(const byte of bytes.subarray(0,124)){
    crc^=byte<<8;
    for(let i=0;i<8;i++) crc=((crc<<1)^((crc&0x8000)?0x1021:0))&0xffff;
  }
  return crc;
}
