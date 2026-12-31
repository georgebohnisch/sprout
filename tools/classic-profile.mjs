import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {lstatSync, readFileSync} from 'node:fs';

// Fixed, synthetic QEMU NIC. Clients supply the name displayed on their own Mac.
const lab = process.env.NATIVE_CLASSIC === '1' || process.argv[3] === '--lab';
export const hostname = (lab ? process.env.CLASSIC_MCP_LAB_HOST ?? 'sprout-1b97117c.home.arpa'
                             : process.env.SPROUT_HOST ?? 'sprout.invalid').toLowerCase();
if (hostname.length>31 || !/^(?:[a-z0-9](?:[a-z0-9-]*[a-z0-9])?\.)+[a-z](?:[a-z0-9-]*[a-z0-9])?$/.test(hostname) ||
    hostname.endsWith('.localhost') || /[^a-z0-9.-]/.test(hostname))
  throw new Error('Use only the DNS name displayed in Sprout Preferences');
// Keep the lab forward explicit even if the user's shell targets a custom port.
const clientPort = process.env.NATIVE_CLASSIC === '1' ? undefined : process.env.SPROUT_PORT;
export const port = clientPort ?? process.env.CLASSIC_MCP_PORT ?? '19862';
if (!/^[1-9][0-9]{0,4}$/.test(port) || Number(port)>65535)
  throw new Error('Port must be a decimal integer from 1 to 65535');
export const scratch = fileURLToPath(new URL('../scratch/classic/', import.meta.url));
function privatePath(path, directory = true) {
  const stat = lstatSync(path);
  if (!(directory ? stat.isDirectory() : stat.isFile() && stat.nlink === 1) ||
      stat.uid !== process.getuid() || (stat.mode & 0o077))
    throw new Error('Expected an owner-only ' + (directory ? 'directory' : 'file') + ' at ' + path);
  return path;
}
export function labProfile() {
  privatePath(scratch);
  const run = readFileSync(privatePath(join(scratch,'live'),false), 'utf8').trim();
  if (!/^run-[a-zA-Z0-9]{8}$/.test(run)) throw new Error('No lab profile');
  return privatePath(join(scratch,run));
}
export function readPrivate(dir,file) {
  return readFileSync(privatePath(join(dir,file),false));
}
