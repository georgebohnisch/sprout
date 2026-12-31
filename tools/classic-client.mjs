// Client-side transport for the official SDK. TLS server name and HTTP authority
// stay fixed. Only the actual socket destination depends on DHCP.
import {isIPv4} from 'node:net';
import {readFileSync} from 'node:fs';
import https from 'node:https';
import http from 'node:http';
import {createRequire} from 'node:module';
import {port,hostname,readPrivate} from './classic-profile.mjs';

export function route(ip,lab=false) {
  if (!isIPv4(ip) || (lab ? ip!=='127.0.0.1' : !/^(10\.|192\.168\.|172\.(1[6-9]|2[0-9]|3[01])\.)/.test(ip)))
    throw new Error(lab ? 'Lab is loopback only' : 'Use the private IPv4 address displayed by Sprout.');
  return (name,options,callback) => {
    if (name!==hostname || options.family===6) return callback(new Error('Unexpected destination'));
    if(options.all) callback(null,[{address:ip,family:4}]);
    else callback(null,ip,4);
  };
}

export function identity(dir,ip,lab) {
  const ca=lab ? readPrivate(dir,'ca.crt') : readFileSync(process.env.SPROUT_CA_FILE ?? process.env.CLASSIC_MCP_CA_FILE ?? process.env.PINK_CA_FILE);
  if(!ca.length) throw new Error('Missing Sprout public CA');
  return {
    lookup:route(ip,lab), servername:hostname, family:4, ca,
    minVersion:'TLSv1.3', rejectUnauthorized:true, ALPNProtocols:['http/1.1'],
  };
}

export function bearer(dir,lab) {
  const token=lab ? readPrivate(dir,'fixture.key').toString() : process.env.SPROUT_TOKEN ?? process.env.CLASSIC_MCP_TOKEN ?? process.env.PINK_TOKEN;
  if(typeof token!=='string'||!/^[0-9a-fA-F]{32}$/.test(token))
    throw new Error('Provide the 32-digit token from Preferences');
  return 'Bearer '+token;
}

// A dialog, app switch or menu triggered by input may outlast the short
// keep-alive window. Release after the response. Never retry an action.
const releaseAfter = new Set(['launch_app','open_document','quit_app','send_appleevent','execute_applescript',
  'click','click_control','mouse_drag','key_press','menu_select','type_text']);

export function modeOptions(lab, choice) {
  const mode=choice??(lab ? process.env.CLASSIC_MCP_LAB_MODE||'http' : 'https-bearer');
  if(!['http','http-bearer','https','https-bearer'].includes(mode)) throw new Error('Invalid server mode');
  const encrypted=mode.startsWith('https');
  if(encrypted && !lab && !process.env.SPROUT_HOST)
    throw new Error('Set SPROUT_HOST to the HTTPS host name in Sprout Preferences.');
  if(lab && !['19862','60443'].includes(port)) throw new Error('Unexpected lab port');
  const endpoint=new URL((encrypted?'https':'http')+'://'+hostname+':'+port+'/mcp');
  return {mode,endpoint,encrypted,token:mode.endsWith('-bearer')};
}

export async function connect(dir,ip,lab=false,choice,observe) {
  const require=createRequire(new URL('../scratch/sdk/package.json',import.meta.url));
  const {Client,StreamableHTTPClientTransport}=require('@modelcontextprotocol/client');
  const {endpoint,encrypted,token}=modeOptions(lab,choice);
  const tls=encrypted?identity(dir,ip,lab):{lookup:route(ip,lab),family:4};
  const credentials=token?{authorization:bearer(dir,lab)}:{};
  const {Agent,request}=encrypted?https:http;
  const agent=new Agent({keepAlive:true,maxSockets:1,maxCachedSessions:0});
  const transport=new StreamableHTTPClientTransport(endpoint,{
    fetch:async (url,options)=>{
      const req=new Request(url,options);
      if (req.url!==endpoint.href || req.method!=='POST') throw new Error('Unexpected MCP request');
      const body=Buffer.from(await req.arrayBuffer());
      const message=JSON.parse(body.toString('utf8'));
      // Keep older physical builds usable. In the lab we explicitly request
      // reuse so the regression actually tests the guest's close response.
      const release=!lab && message.method==='tools/call' && releaseAfter.has(message.params?.name);
      const headers={...Object.fromEntries(req.headers),...credentials,host:encrypted||lab?endpoint.host:ip+':'+port,connection:release?'close':'keep-alive',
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
            if(lab && observe)observe({tool:message.params?.name,reused:q.reusedSocket,
              connection:res.headers.connection});
            resolve(new Response(Buffer.concat(chunks),{status:200,headers:res.headers}));
          });
        });
        q.on('error',reject);
        q.end(body);
      });
    },
  });
  const client=new Client({name:'sprout-check',version:'1.0.0'},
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
