// One-way release packaging on macOS. The only enrollment data on the
// allowlist is an authenticated ciphertext. Never copy the profile directory.
import {execFileSync} from 'node:child_process';
import {lstatSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {createHash} from 'node:crypto';
import {profile,readPrivate,scratch} from './pink-profile.mjs';

const mode=process.argv[2];
if(process.platform!=='darwin'||process.argv.length!==3||!['preview','stage','verify'].includes(mode))
  throw new Error('On Vega use node tools/pink-stage.mjs preview | stage | verify');
process.umask(0o077);
const root='/Volumes/Shared/classic-mcp';
const publishing=mode==='stage';
const preview=mode==='preview';
const dir=profile(false);
const blob=readPrivate(dir,'MCP Identity');
if (readPrivate(dir,'enrollment').toString()!=='Pink Mac\n' ||
    blob.length<=65536 || blob.length>70*1024 || blob.subarray(0,8).toString()!=='PINKMCP1')
  throw new Error('Expected sealed hardware enrollment');
const raw=readFileSync(join(scratch,'PinkMCP.bin'));
const dataSize=raw.readUInt32BE(83), forkSize=raw.readUInt32BE(87);
const pad=n=>Math.ceil(n/128)*128;
const forkStart=128+pad(dataSize);
if(raw[0] || raw[1]!==7 || raw.toString('ascii',2,9)!=='PinkMCP' ||
    raw.toString('ascii',65,73)!=='APPLMcPk' || !dataSize || !forkSize ||
    raw.length!==forkStart+pad(forkSize))
  throw new Error('Expected a complete APPL/McPk MacBinary');
const data=raw.subarray(128,128+dataSize);
const resource=raw.subarray(forkStart,forkStart+forkSize);
if(!data.equals(readFileSync(join(scratch,'PinkMCP.APPL'))))throw new Error('MacBinary mismatch');
const ascii=path=>{
  const text=readFileSync(new URL(path,import.meta.url),'utf8');
  if(/[^\x00-\x7f]/.test(text))throw new Error('Need Mac Roman encoding for '+path);
  return Buffer.from(text.replace(/\r?\n/g,'\r'));
};
const files=[
  ['PinkMCP.bin',raw],
  ['MCP Identity',blob],
  ['Read Me',ascii('pink-readme.txt'),'TEXTttxt'],
  ['Notices',Buffer.concat([ascii('../docs/credits.md'),ascii('../docs/yyjson-LICENSE.txt'),
    ascii('../../classic-mcp/scratch/Retro68/binutils/zlib/LICENSE')]),'TEXTttxt'],
  ['Mbed TLS License',ascii('../scratch/mbedtls-4.1.2/LICENSE'),'TEXTttxt'],
  ['TF PSA License',ascii('../scratch/mbedtls-4.1.2/tf-psa-crypto/LICENSE'),'TEXTttxt'],
  ['PinkMCP',data,'APPLMcPk'],
];
if(!preview && (!lstatSync('/Volumes/Shared').isDirectory() || !lstatSync(root).isDirectory() ||
    lstatSync('/Volumes/Shared').dev===lstatSync('/Volumes').dev))
  throw new Error('Mount Shared first');
const out=preview?mkdtempSync(join(scratch,'preview-')):join(root,'Pink HTTPS');
if(publishing)mkdirSync(out); // intentional EEXIST, never overwrite
if(!lstatSync(out).isDirectory())throw new Error('Expected an ordinary folder');
for(const [name,bytes,codes] of files){
  const path=join(out,name);
  const fork=path+'/..namedfork/rsrc';
  const attr='com.apple.FinderInfo';
  if(mode!=='verify'){
    writeFileSync(path,bytes,{flag:'wx'});
    if (name==='PinkMCP')writeFileSync(fork,resource);
    if(codes)execFileSync('/usr/bin/xattr',['-wx',attr,Buffer.from(codes).toString('hex')+'00'.repeat(24),path]);
  }
  if(!lstatSync(path).isFile() || !readFileSync(path).equals(bytes))throw new Error('Data mismatch '+name);
  if(name==='PinkMCP'&&!readFileSync(fork).equals(resource))throw new Error('Resource mismatch');
  if(codes){
    const hex=execFileSync('/usr/bin/xattr',['-px',attr,path],{encoding:'utf8'}).replace(/\s/g,'');
    if(!hex.toLowerCase().startsWith(Buffer.from(codes).toString('hex')))throw new Error('Finder type mismatch');
  }
}
const allowed=files.map(f=>f[0]);
if(readdirSync(out).some(name=>name!=='.DS_Store' && !allowed.includes(name)))
  throw new Error('Unexpected additional files in the staging folder');
console.log('Verified',out,'APPL/McPk',dataSize,'data +',forkSize,'resource bytes, sealed identity and notes');
console.log('MacBinary SHA-256',createHash('sha256').update(raw).digest('hex'));
