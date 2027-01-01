// Uses only the loopback forward and throwaway credentials of a running QEMU lab.
import assert from 'node:assert/strict';
import https from 'node:https';
import {execFileSync} from 'node:child_process';
import http from 'node:http';
import {X509Certificate} from 'node:crypto';
import {setTimeout as pause} from 'node:timers/promises';
import {labProfile,readPrivate,hostname,port} from './classic-profile.mjs';
import {identity,route,bearer,connect,modeOptions} from './classic-client.mjs';

const dir=labProfile();
const {endpoint,encrypted,token,mode}=modeOptions(true);
const {Agent}=encrypted?https:http;
const probe=(options={},headers={},body='{}',agent=false,secure=encrypted)=>new Promise((resolve,reject)=>{
  const target=new URL(endpoint);
  target.protocol=secure?'https:':'http:';
  target.port=port;
  const q=(secure?https:http).request(target,{lookup:route('127.0.0.1',true),family:4,servername:hostname,
    minVersion:'TLSv1.3',rejectUnauthorized:true,...options,method:'POST',agent,
    headers:{host:endpoint.host,connection:agent?'keep-alive':'close',accept:'application/json, text/event-stream',
      'content-type':'application/json','mcp-protocol-version':'2025-11-25','content-length':Buffer.byteLength(body),...headers},
    signal:AbortSignal.timeout(8000)},res=>{
    res.resume();
    res.once('end',()=>resolve([res.statusCode,q.reusedSocket,res.headers]));
    res.on('error',reject);
  });
  q.on('error',reject);
  q.end(body);
});
const blocked=err=>/ECONNRESET|ECONNREFUSED|EPROTO|ERR_SSL_/.test(err.code);
if(process.argv[2]==='closed'){
  for(const secure of [false,true])await assert.rejects(probe({},{},'{}',false,secure),blocked);
  console.log('PASS no HTTP or TLS response before start or after stop');
}else{
  assert.equal(process.argv[2],'live');
  const ip=process.argv[3]||'10.0.2.15';
  assert.ok(['10.0.2.15','10.0.3.15'].includes(ip));
  const tls=encrypted?identity(dir,'127.0.0.1',true):{};
  const authorization=token?bearer(dir,true):'Bearer '+'0'.repeat(32);
  const credential=token?{authorization}:{};
  const ping='{"jsonrpc":"2.0","id":4,"method":"ping"}';
  const list='{"jsonrpc":"2.0","id":3,"method":"tools/list"}';
  const sensitive='{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"screenshot"}}';
  await assert.rejects(probe({},{},list,false,!encrypted),err=>blocked(err)||err.code==='HPE_INVALID_CONSTANT');
  console.log('PASS',mode,'other transport refused');
  if(encrypted){
    await assert.rejects(probe({ca:[]}),err=>/SELF_SIGNED|UNABLE_TO_VERIFY|UNABLE_TO_GET_ISSUER/.test(err.code));
    await assert.rejects(probe({...tls,servername:'different.home.arpa'}),{code:'ERR_TLS_CERT_ALTNAME_INVALID'});
    console.log('PASS untrusted CA and wrong server name rejected');
  }
  const status=async (expected,headers={},body=list)=>assert.equal((await probe(tls,headers,body))[0],expected);
  await status(200,{host:ip+':'+port,...credential},ping);
  for(const other of ['pink-mac.home.arpa','sprout-1b97117c.home.arpa','sprout-6c9021ea.home.arpa','lab-g3.home.arpa','cancel.home.arpa'])
    if(other!==hostname) await status(403,{host:other+':'+port,...credential});
  const wrong=port==='19862'?'60443':'19862';
  for(const host of ['outside.invalid:'+port,'10.0.4.15:'+port,hostname,ip+':'+wrong,
                      hostname+':'+wrong,hostname+':0'+port,ip+':'+port+':80',ip+':+'+port])
    await status(403,{host,...credential});

  for(const header of ['origin','x-forwarded-for','forwarded','via'])await status(403,{[header]:'null',...credential});
  await status(400,{authorization:[authorization,authorization]});
  console.log('PASS direct guest IP, Host, Origin, forwarding and duplicate header checks');
  if(token){
    await status(401,{},sensitive);
    const script=JSON.stringify({jsonrpc:'2.0',id:5,method:'tools/call',
      params:{name:'execute_applescript',arguments:{source:'return 6 * 7'}}});
    await status(401,{authorization:'Bearer '+'0'.repeat(32)},script);
    await status(401,{authorization:'Bearer  '+authorization.slice(7)},
      JSON.stringify({jsonrpc:'2.0',id:6,method:'tools/call',
        params:{name:'get_script_dictionary',arguments:{app:'Finder'}}}));
    await status(401,{authorization:'Basic invalid'},sensitive.replace('screenshot','get_network_info'));
    const [code,,headers]=await probe(tls,{},list);
    assert.equal(code,401);
    assert.equal(headers['www-authenticate'],'Bearer realm="Sprout"');
    await status(429,{authorization});
    await pause(3300);
    const agent=new Agent({keepAlive:true,maxSockets:1,maxCachedSessions:0});
    try{
      assert.equal((await probe(tls,{authorization},ping,agent))[0],200);
      const [denied,reused]=await probe(tls,{},list,agent);
      assert.equal(reused,true);assert.equal(denied,401);
    }finally{agent.destroy();}
    for(const name of ['list_extensions','list_control_panels','list_scripting_additions','list_fonts'])
      await status(401,{},JSON.stringify({jsonrpc:'2.0',id:7,method:'tools/call',params:{name,arguments:{detailed:true}}}));
    await pause(3300); // The four inventory requests plus the reused socket reach the retry limit.
    console.log('PASS',mode,'all four inventory calls refused without a bearer token');
    // Use harmless fixtures even if a request is unexpectedly accepted. Check a
    // valid ping after each group, below the five-failure throttle tested above.
    const path='MCP TLS:Sprout';
    const requests=[
      ['get_front_state',{}],['get_dialog_text',{}],['get_menu_state',{menu:'File',item:'Quit'}],
      ['click_control',{label:'No Such Button'}],['wait_for_process',{name:'Finder',timeout_ms:0}],
      ['wait_for_file',{path,timeout_ms:0}],['wait_for_screen_change',{width:8,height:8,timeout_ms:0}],
      ['get_application_info',{path}],['get_file_info',{path}],
      ['list_resources',{path}],['get_resource',{path,resource_type:'SIZE',id:-1}],
      ['edit_text',{path:'MCP TLS:Missing.txt',old_text:'one',new_text:'two'}],
      ['compare_files',{source:path,destination:path}]
    ];
    for(let i=0;i<requests.length;i++){
      const [name,args]=requests[i];
      await status(401,{},JSON.stringify({jsonrpc:'2.0',id:8+i,method:'tools/call',params:{name,arguments:args}}));
      if((i+1)%4===0)await status(200,{authorization},ping);
    }
    console.log('PASS',mode,requests.length,'automation and development calls refused without a bearer token');
    console.log('PASS Host, Origin, duplicate, missing and wrong token, sensitive call, throttling and same-socket reauthorization');
  }else{
    await status(400,{authorization});
    await status(200);
    console.log('PASS anonymous discovery, unsolicited credential rejected');
  }
  for(const ip of ['192.168.1.225','10.0.3.15','172.31.255.2']){
    route(ip)(hostname,{all:true},(err,list)=>{assert.ifError(err);assert.equal(list[0].address,ip);});
    assert.throws(()=>route(ip,true));
  }
  for(const ip of ['127.0.0.1','172.32.0.1','169.254.1.1','8.8.8.8','::1','host','10.0.1.1:80'])
    assert.throws(()=>route(ip));
  // Read the emulated NIC independently of the app. This guest is restricted,
  // so slirp provides a DHCP server but no default route or DNS options.
  const qmp=execFileSync(process.execPath,['tools/native-qmp.mjs','status'],
    {encoding:'utf8',env:{...process.env,NATIVE_CLASSIC:'1'}});
  const nic=qmp.match(/model=sungem,macaddr=([a-f0-9:]{17})/i);
  assert.ok(nic && qmp.includes('restrict=on'));
  const {client,close}=await connect(dir,'127.0.0.1',true);
  try{
    const call=async(name,args={})=>client.callTool({name,arguments:args});
    const network=await call('get_network_info');
    assert.ok(!network.isError && network.content[0].text.includes('IPv4 '+ip));
    assert.deepEqual(network.structuredContent,{
      ipAddress:ip,subnetMask:'255.255.255.0',broadcastAddress:null,
      gateway:null,dnsServers:null,macAddress:nic[1].toUpperCase(),mtu:1500,
      dhcpEnabled:true,dhcpServer:ip.replace(/\.15$/,'.2'),dhcpDnsServers:null
    });
    const invalid=await call('get_network_info',{host:'example.invalid'});
    assert.ok(invalid.isError && /Unknown argument/.test(invalid.content[0].text));
    console.log('PASS',mode,'get_network_info matches QEMU NIC and private DHCP on',ip);
    const resp=await call('get_status');
    assert.ok(!resp.isError && /Mac OS 9\.2\.1/.test(resp.content[0].text));
    if(encrypted){
      const pem=await call('read_text',{path:'Untitled:Desktop Folder:Sprout.pem'});
      assert.ok(!pem.isError);
      const text=pem.content[0].text.replace(/\r\n?/g,'\n');
      assert.ok(!text.includes('PRIVATE'));
      assert.deepEqual(new X509Certificate(text).raw,new X509Certificate(readPrivate(dir,'ca.crt')).raw);
    }
  }finally{await close();}
  console.log('PASS routes and status'+(encrypted?', exported public CA matches verified TLS root':''));
}
