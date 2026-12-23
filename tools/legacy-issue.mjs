// Historical mutual TLS build only (9b98bb4). Current Classic MCP generates its keys on OS 9.
// Issue a new, independent trust domain. No network, Keychain or host DNS edits.
import {execFileSync} from 'node:child_process';
import {createCipheriv, createHash, createPrivateKey, randomBytes, X509Certificate} from 'node:crypto';
import {mkdirSync, unlinkSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {hardware, parent, hostname, privatePath, profile, readPrivate} from './classic-profile.mjs';

process.umask(0o077);
const lab = process.argv[2] === 'lab';
if (process.argv.length !== 3 || (!lab && process.argv[2] !== 'pink'))
  throw new Error('Usage: node tools/legacy-issue.mjs pink | lab (new lab boot only)');
if (!lab) {
  mkdirSync(parent, {mode:0o700, recursive:true});
  privatePath(parent);
  mkdirSync(hardware, {mode:0o700}); // Never overwrite an enrollment.
}
const dir = profile(lab);
const write = (file,data) => writeFileSync(join(dir,file),data,{flag:'wx',mode:0o600});
const read = file => readPrivate(dir,file);
const erase = file => unlinkSync(join(dir,file));
const openssl = (...args) => execFileSync('openssl', args, {cwd:dir,stdio:['ignore','pipe','pipe']});
const days = lab ? '2' : '365';
const before = new Date(Date.now()-86400000).toISOString().slice(0,19).replace(/\D/g,'')+'Z';
const keyArgs = ['-newkey','ec','-pkeyopt','ec_paramgen_curve:P-256','-noenc'];
const domain = lab ? 'Disposable QEMU' : 'Pink Mac';
write('enrollment',domain+'\n'); // fail before OpenSSL if reused
openssl('req','-new','-x509',...keyArgs,'-keyout','ca.key','-out','ca.crt',
  '-not_before',before,'-days',days,'-sha256','-subj','/CN='+domain+' Private Issuer',
  '-addext','basicConstraints=critical,CA:TRUE,pathlen:0','-addext','keyUsage=critical,keyCertSign,cRLSign');
function issue(name,serial) {
  const server = name === 'server';
  openssl('req','-new',...keyArgs,'-keyout',name+'.key','-out',name+'.csr',
    '-subj','/CN='+(server ? hostname : domain+' Vega '+name));
  write(name+'.ext', 'basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\n' +
    (server ? 'extendedKeyUsage=serverAuth\nsubjectAltName=DNS:'+hostname+'\n' : 'extendedKeyUsage=clientAuth\n'));
  openssl('x509','-req','-in',name+'.csr','-CA','ca.crt','-CAkey','ca.key','-set_serial',String(serial),
    '-not_before',before,'-days',days,'-sha256','-extfile',name+'.ext','-out',name+'.crt');
  openssl('verify','-CAfile','ca.crt','-purpose',server?'sslserver':'sslclient',
    ...(server ? ['-verify_hostname',hostname] : []),name+'.crt');
  erase(name+'.csr');
  erase(name+'.ext');
}
issue('server',2);
issue('client',3);
if (lab) issue('other',4);
erase('ca.key');
const cert = name => new X509Certificate(read(name+'.crt'));
const server = cert('server');
const pem = read('server.key');
const key = createPrivateKey(pem);
pem.fill(0);
if (!server.checkPrivateKey(key) || !cert('client').checkPrivateKey(createPrivateKey(read('client.key'))))
  throw new Error('Key mismatch');
erase('server.key');
const privateDER = key.export({type:'sec1',format:'der'});
const code = randomBytes(16);
function seal(filename) {
  const digest = createHash('blake2b512').update(code).digest();
  const magic = Buffer.from('PINKMCP1'), nonce = randomBytes(12);
  const cipher = createCipheriv('chacha20-poly1305',digest.subarray(0,32),nonce,{authTagLength:16});
  digest.fill(0);
  cipher.setAAD(magic);
  const fields = [randomBytes(8),randomBytes(32)];
  for (const der of [cert('ca').raw,Buffer.from(server.raw),cert('client').raw,Buffer.from(privateDER)]) {
    if (der.length > 1024) throw new Error('Oversized credential');
    const size = Buffer.alloc(2);
    size.writeUInt16BE(der.length);
    fields.push(size,der);
  }
  fields.push(randomBytes(256*256));
  const encrypted = [];
  for(const buf of fields) {
    encrypted.push(cipher.update(buf));
    buf.fill(0);
  }
  encrypted.push(cipher.final());
  write(filename, Buffer.concat([magic,nonce,cipher.getAuthTag(),...encrypted]));
}
seal('MCP Identity');
// A second cold snapshot must have its own seed pool and receipt ID. Keep
// both certificate pins unchanged for the two-subnet test.
if (lab && process.env.CLASSIC_MCP_MOVE_TEST==='1') seal('Next Identity');
privateDER.fill(0);
write('Unlock Code.txt',code.toString('hex').toUpperCase().match(/..../g).join(' ')+'\n');
code.fill(0);
console.log(domain, 'issued for', hostname, 'through', server.validTo, '(no IP SAN)');
