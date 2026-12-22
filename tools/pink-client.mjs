// Client-side transport for the official SDK. TLS server name and HTTP authority
// stay fixed. Only the actual socket destination depends on DHCP.
import {isIPv4} from 'node:net';
import {checkServerIdentity} from 'node:tls';
import {X509Certificate} from 'node:crypto';
import {Agent,request} from 'node:https';
import {createRequire} from 'node:module';
import {endpoint,hostname,readPrivate} from './pink-profile.mjs';

export function route(ip,lab=false) {
  if (!isIPv4(ip) || (lab ? ip!=='127.0.0.1' : !/^(10\.|192\.168\.|172\.(1[6-9]|2[0-9]|3[01])\.)/.test(ip)))
    throw new Error(lab ? 'Lab is loopback only' : 'Use the private IPv4 address displayed by PinkMCP.');
  return (name,options,callback) => {
    if (name!==hostname || options.family===6) return callback(new Error('Unexpected destination'));
    if(options.all) callback(null,[{address:ip,family:4}]);
    else callback(null,ip,4);
  };
}

export function identity(dir,ip,lab) {
  const pinned = new X509Certificate(readPrivate(dir,'server.crt'));
  return {
    lookup:route(ip,lab), servername:hostname, family:4,
    ca:readPrivate(dir,'ca.crt'), cert:readPrivate(dir,'client.crt'), key:readPrivate(dir,'client.key'),
    minVersion:'TLSv1.3', rejectUnauthorized:true, ALPNProtocols:['http/1.1'],
    checkServerIdentity(name,cert) {
      if (name!==hostname) return new Error('Wrong server name');
      return checkServerIdentity(hostname,cert) ||
        (!cert.raw.equals(pinned.raw) ? new Error('Unrecognized PinkMCP certificate') : undefined);
    },
  };
}

// On real OS 9, launching or opening a document can suspend the server for
// longer than its short keep-alive window. End that response cleanly so the
// next call uses a fresh authenticated socket. Never replay the operation.
const releaseAfter = new Set(['launch_app','open_document','activate_app','quit_app','send_appleevent']
  .map(name=>'classic_mac_'+name));

export async function connect(dir,ip,lab=false) {
  const require=createRequire(new URL('../scratch/sdk/package.json',import.meta.url));
  const {Client,StreamableHTTPClientTransport}=require('@modelcontextprotocol/client');
  const tls=identity(dir,ip,lab);
  const agent=new Agent({keepAlive:true,maxSockets:1,maxCachedSessions:0});
  const transport=new StreamableHTTPClientTransport(endpoint,{
    fetch:async (url,options)=>{
      const req=new Request(url,options);
      if (req.url!==endpoint.href || req.method!=='POST') throw new Error('Unexpected MCP request');
      const body=Buffer.from(await req.arrayBuffer());
      const message=JSON.parse(body.toString('utf8'));
      const release=message.method==='tools/call' && releaseAfter.has(message.params?.name);
      const headers={...Object.fromEntries(req.headers),host:endpoint.host,connection:release?'close':'keep-alive',
        'content-length':String(body.length)};
      return new Promise((resolve,reject)=>{
        const q=request(endpoint,{...tls,method:'POST',headers,agent,
          signal:AbortSignal.any([req.signal,AbortSignal.timeout(15000)])},res=>{
          const chunks=[];
          let size=0;
          res.on('error',reject);
          res.on('data',chunk=>{
            size+=chunk.length;
            if(size>10*1024*1024)res.destroy(new Error('Oversize response'));
            else chunks.push(chunk);
          });
          res.on('end',()=>{
            if(!res.complete || res.statusCode!==200) return reject(new Error('HTTP '+res.statusCode));
            resolve(new Response(Buffer.concat(chunks),{status:200,headers:res.headers}));
          });
        });
        q.on('error',reject);
        q.end(body);
      });
    },
  });
  const client=new Client({name:'vega-pink-check',version:'1.0.0'},
    {versionNegotiation:{mode:'auto',probe:{timeoutMs:10000}}});
  const close=async()=>{try{await client.close();}finally{agent.destroy();}};
  try {
    await client.connect(transport);
    return {client,close};
  } catch (err) {
    await close();
    throw err;
  }
}
