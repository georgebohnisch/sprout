import {homedir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {lstatSync, readFileSync} from 'node:fs';

export const hostname = 'pink-mac.home.arpa';
export const endpoint = new URL('https://' + hostname + ':19862/mcp');
export const parent = join(homedir(), 'Library/Application Support/Classic MCP Native');
export const hardware = join(parent, 'Pink Mac');
export const scratch = fileURLToPath(new URL('../scratch/classic/', import.meta.url));
export function privatePath(path, directory = true) {
  const stat = lstatSync(path);
  if (!(directory ? stat.isDirectory() : stat.isFile() && stat.nlink === 1) ||
      stat.uid !== process.getuid() || (stat.mode & 0o077))
    throw new Error('Expected an owner-only ' + (directory ? 'directory' : 'file') + ' at ' + path);
  return path;
}
export function profile(lab) {
  if (!lab) {
    privatePath(parent);
    return privatePath(hardware);
  }
  privatePath(scratch);
  const run = readFileSync(privatePath(join(scratch,'live'),false), 'utf8').trim();
  if (!/^run-[a-zA-Z0-9]{8}$/.test(run)) throw new Error('No lab profile');
  return privatePath(join(scratch,run));
}
export function readPrivate(dir,file) {
  return readFileSync(privatePath(join(dir,file),false));
}
