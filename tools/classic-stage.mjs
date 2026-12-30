// Key-free local package. Never access either generation of enrollment.
import {execFileSync} from 'node:child_process';
import {lstatSync, mkdtempSync, readFileSync, readdirSync, writeFileSync} from 'node:fs';
import {join,resolve} from 'node:path';
import {createHash} from 'node:crypto';
import {appVersion,packageName,headerCRC} from './classic-release.mjs';
import {scratch} from './classic-profile.mjs';

if(process.platform!=='darwin'||process.argv.length!==3||process.argv[2]!=='preview')
  throw new Error('On macOS use node tools/classic-stage.mjs preview');
process.umask(0o077);
const raw=readFileSync(join(scratch,'Sprout.bin'));
const dataSize=raw.readUInt32BE(83), forkSize=raw.readUInt32BE(87);
const pad=n=>Math.ceil(n/128)*128;
const forkStart=128+pad(dataSize);
if(!(raw[73]&0x20) || raw[0] || raw[1]!==6 || raw.toString('ascii',2,8)!=='Sprout' ||
    raw.toString('ascii',65,73)!=='APPLMcPk' || !dataSize || !forkSize ||
    raw.length!==forkStart+pad(forkSize))
  throw new Error('Expected a complete APPL/McPk MacBinary');
// Check the real Finder filename and MacBinary header, including its CRC.
if(raw.readUInt16BE(124)!==headerCRC(raw))throw new Error('MacBinary header CRC mismatch');
const data=raw.subarray(128,128+dataSize);
if(!data.includes('api.github.com:443') || !data.includes('release-assets.githubusercontent.com:443') ||
    data.includes('10.0.2.100:443') || data.includes('10.0.2.101:443'))
  throw new Error('Rebuild without SPROUT_UPDATE_LAB before packaging');
const resource=raw.subarray(forkStart,forkStart+forkSize);
if(!data.equals(readFileSync(join(scratch,'Sprout.APPL'))))throw new Error('MacBinary mismatch');
if(!resource.includes('About Sprout') || !resource.includes(`Sprout ${appVersion}`) ||
    !resource.includes('vers') || !data.includes('"title":"Sprout"') ||
    !data.includes('"name":"Sprout"') || /classic ?mcp|pink[- ]?mcp/i.test(raw.toString('latin1')))
  throw new Error('Incorrect application or resource labels');
const macText=path=>{
  const text=readFileSync(path.startsWith('/')?path:new URL(path,import.meta.url),'utf8')
    .replaceAll('@CLASSIC_VERSION@',appVersion).replace(/\r?\n/g,'\r');
  if(/^[\x00-\x7f]*$/.test(text))return Buffer.from(text);
  return execFileSync('/usr/bin/iconv',['-f','UTF-8','-t','MACINTOSH'],{input:text});
};
const zlibLicense='binutils/zlib/LICENSE';
const files=[
  [packageName,raw],
  ['Update Notes',macText('classic-update.txt'),'TEXTttxt'],
  ['Read Me',macText('classic-readme.txt'),'TEXTttxt'],
  ['Sprout License',macText('../LICENSE'),'TEXTttxt'],
  ['Notices',Buffer.concat([macText('../docs/credits.md'),macText('../docs/yyjson-LICENSE.txt'),
    macText('../scratch/jitterentropy/LICENSE'),
    macText('../scratch/classicnet/NOTICE'),macText('../scratch/classicnet/LICENSE'),
    macText(process.env.RETRO68_SOURCE?resolve(process.env.RETRO68_SOURCE,zlibLicense):
      '../../classic-mcp/scratch/Retro68/'+zlibLicense)]),'TEXTttxt'],
  ['Mbed TLS License',macText('../scratch/mbedtls-4.1.2/LICENSE'),'TEXTttxt'],
  ['TF PSA License',macText('../scratch/mbedtls-4.1.2/tf-psa-crypto/LICENSE'),'TEXTttxt'],
  ['Sprout',data,'APPLMcPk'],
];
const out=mkdtempSync(join(scratch,'preview-'));
if(!lstatSync(out).isDirectory())throw new Error('Expected an ordinary folder');
for(const [name,bytes,codes] of files){
  const path=join(out,name);
  const fork=path+'/..namedfork/rsrc';
  const attr='com.apple.FinderInfo';
  writeFileSync(path,bytes,{flag:'wx'});
  if (name==='Sprout')writeFileSync(fork,resource);
  if(codes)execFileSync('/usr/bin/xattr',['-wx',attr,Buffer.from(codes).toString('hex')+(name==='Sprout'?'20':'00')+'00'.repeat(23),path]);
  if(!lstatSync(path).isFile() || !readFileSync(path).equals(bytes))throw new Error('Data mismatch '+name);
  if(name==='Sprout'&&!readFileSync(fork).equals(resource))throw new Error('Resource mismatch');
  if(codes){
    const hex=execFileSync('/usr/bin/xattr',['-px',attr,path],{encoding:'utf8'}).replace(/\s/g,'');
    if(name==='Sprout' && !(parseInt(hex.slice(16,18),16)&32))throw new Error('Missing Finder bundle flag');
    if(!hex.toLowerCase().startsWith(Buffer.from(codes).toString('hex')))throw new Error('Finder type mismatch');
  }
}
const allowed=files.map(f=>f[0]);
if(readdirSync(out).some(name=>name!=='.DS_Store' && !allowed.includes(name)))
  throw new Error('Unexpected additional files in the staging folder');
console.log('Verified',out,'APPL/McPk',dataSize,'data +',forkSize,'resource bytes,','key-free application and notices');
console.log('MacBinary SHA-256',createHash('sha256').update(raw).digest('hex'));
