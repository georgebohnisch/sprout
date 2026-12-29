// Key-free local package. Never access either generation of enrollment.
import {execFileSync} from 'node:child_process';
import {lstatSync, mkdtempSync, readFileSync, readdirSync, writeFileSync} from 'node:fs';
import {join,resolve} from 'node:path';
import {createHash} from 'node:crypto';
import {scratch} from './classic-profile.mjs';

if(process.platform!=='darwin'||process.argv.length!==3||process.argv[2]!=='preview')
  throw new Error('On macOS use node tools/classic-stage.mjs preview');
process.umask(0o077);
const raw=readFileSync(join(scratch,'ClassicMCP.bin'));
const dataSize=raw.readUInt32BE(83), forkSize=raw.readUInt32BE(87);
const pad=n=>Math.ceil(n/128)*128;
const forkStart=128+pad(dataSize);
if(!(raw[73]&0x20) || raw[0] || raw[1]!==11 || raw.toString('ascii',2,13)!=='Classic MCP' ||
    raw.toString('ascii',65,73)!=='APPLMcPk' || !dataSize || !forkSize ||
    raw.length!==forkStart+pad(forkSize))
  throw new Error('Expected a complete APPL/McPk MacBinary');
// Check the real Finder filename and MacBinary header, including its CRC.
let crc=0;
for(const byte of raw.subarray(0,124)){
  crc^=byte<<8;
  for(let i=0;i<8;i++)crc=((crc<<1)^((crc&0x8000)?0x1021:0))&0xffff;
}
if(raw.readUInt16BE(124)!==crc)throw new Error('MacBinary header CRC mismatch');
const data=raw.subarray(128,128+dataSize);
const resource=raw.subarray(forkStart,forkStart+forkSize);
if(!data.equals(readFileSync(join(scratch,'ClassicMCP.APPL'))))throw new Error('MacBinary mismatch');
if(!resource.includes('About Classic MCP') || !resource.includes('Classic MCP 0.4.8') ||
    !resource.includes('vers') || !data.includes('"title":"Classic MCP"') ||
    !data.includes('"name":"ClassicMCP"') || /pink[- ]?mcp/i.test(raw.toString('latin1')))
  throw new Error('Incorrect application or resource labels');
const ascii=path=>{
  const text=readFileSync(path.startsWith('/')?path:new URL(path,import.meta.url),'utf8');
  if(/[^\x00-\x7f]/.test(text))throw new Error('Need Mac Roman encoding for '+path);
  return Buffer.from(text.replace(/\r?\n/g,'\r'));
};
const zlibLicense='binutils/zlib/LICENSE';
const files=[
  ['ClassicMCP-0.4.8.bin',raw],
  ['Update Notes',ascii('classic-update.txt'),'TEXTttxt'],
  ['Read Me',ascii('classic-readme.txt'),'TEXTttxt'],
  ['Notices',Buffer.concat([ascii('../docs/credits.md'),ascii('../docs/yyjson-LICENSE.txt'),
    ascii(process.env.RETRO68_SOURCE?resolve(process.env.RETRO68_SOURCE,zlibLicense):
      '../../classic-mcp/scratch/Retro68/'+zlibLicense)]),'TEXTttxt'],
  ['Mbed TLS License',ascii('../scratch/mbedtls-4.1.2/LICENSE'),'TEXTttxt'],
  ['TF PSA License',ascii('../scratch/mbedtls-4.1.2/tf-psa-crypto/LICENSE'),'TEXTttxt'],
  ['Classic MCP',data,'APPLMcPk'],
];
const out=mkdtempSync(join(scratch,'preview-'));
if(!lstatSync(out).isDirectory())throw new Error('Expected an ordinary folder');
for(const [name,bytes,codes] of files){
  const path=join(out,name);
  const fork=path+'/..namedfork/rsrc';
  const attr='com.apple.FinderInfo';
  writeFileSync(path,bytes,{flag:'wx'});
  if (name==='Classic MCP')writeFileSync(fork,resource);
  if(codes)execFileSync('/usr/bin/xattr',['-wx',attr,Buffer.from(codes).toString('hex')+(name==='Classic MCP'?'20':'00')+'00'.repeat(23),path]);
  if(!lstatSync(path).isFile() || !readFileSync(path).equals(bytes))throw new Error('Data mismatch '+name);
  if(name==='Classic MCP'&&!readFileSync(fork).equals(resource))throw new Error('Resource mismatch');
  if(codes){
    const hex=execFileSync('/usr/bin/xattr',['-px',attr,path],{encoding:'utf8'}).replace(/\s/g,'');
    if(name==='Classic MCP' && !(parseInt(hex.slice(16,18),16)&32))throw new Error('Missing Finder bundle flag');
    if(!hex.toLowerCase().startsWith(Buffer.from(codes).toString('hex')))throw new Error('Finder type mismatch');
  }
}
const allowed=files.map(f=>f[0]);
if(readdirSync(out).some(name=>name!=='.DS_Store' && !allowed.includes(name)))
  throw new Error('Unexpected additional files in the staging folder');
console.log('Verified',out,'APPL/McPk',dataSize,'data +',forkSize,'resource bytes,','key-free application and notices');
console.log('MacBinary SHA-256',createHash('sha256').update(raw).digest('hex'));
