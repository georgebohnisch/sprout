import assert from 'node:assert/strict';
import {crc32,inflateSync} from 'node:zlib';

// Decode the guest's output independently of its PNG writer. Validate
// chunk checksums, color format, packed row widths and unfiltered data.
export function decodePng(response, depth, format, entries=248) {
  assert.ok(!response.isError);
  const block=response.content[0], info=response.structuredContent;
  assert.equal(block.mimeType,'image/png');
  const bytes=Buffer.from(block.data,'base64');
  assert.equal(bytes.length,info.pngBytes);
  assert.equal(bytes.subarray(0,8).toString('hex'),'89504e470d0a1a0a');
  const width=Math.ceil(info.width/info.step), height=Math.ceil(info.height/info.step);
  assert.equal(bytes.readUInt32BE(16),width);
  assert.equal(bytes.readUInt32BE(20),height);
  assert.equal(bytes[24],depth);
  assert.equal(bytes[25],format);
  assert.match(info.signature,/^[0-9a-f]{8}$/);
  const blocks=[];
  let palette=null, end=false;
  for(let p=8;p<bytes.length;){
    const n=bytes.readUInt32BE(p),tag=bytes.toString('ascii',p+4,p+8);
    const data=bytes.subarray(p+8,p+8+n);
    assert.equal(crc32(bytes.subarray(p+4,p+8+n)),bytes.readUInt32BE(p+8+n));
    if(tag==='IDAT')blocks.push(data);
    if(tag==='PLTE')palette=data;
    p+=12+n;
    if(tag==='IEND')end=p===bytes.length;
  }
  assert.equal(palette?.length??0,format===3?entries*3:0);
  assert.ok(end);
  const stride=1+Math.ceil(width*depth*(format===2?3:1)/8);
  const pixels=inflateSync(Buffer.concat(blocks),{maxOutputLength:stride*height});
  assert.equal(pixels.length,stride*height);
  for(let i=0;i<height;i++)assert.equal(pixels[i*stride],0);
  assert.ok(pixels.some(x=>x!==0));
  return {info,width,height,stride,pixels,palette};
}
