// Stock MCP SDK fetch, certificate verification and requestInit headers.
// Only the test process's DNS resolver is replaced. Never reach the LAN.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createRequire, syncBuiltinESMExports} from 'node:module';
import dns from 'node:dns';
import {profile} from './classic-profile.mjs';
import {bearer,route,modeOptions} from './classic-client.mjs';
const dir=profile(true);
const {endpoint,encrypted,token,mode}=modeOptions(true);
if(encrypted) assert.equal(process.env.NODE_EXTRA_CA_CERTS,dir+'/ca.crt');
dns.lookup=route('127.0.0.1',true);
syncBuiltinESMExports();
const require=createRequire(new URL('../scratch/sdk/package.json',import.meta.url));
const {Client,StreamableHTTPClientTransport}=require('@modelcontextprotocol/client');
const client=new Client({name:'classic-mcp-sdk',version:'1.0.0'},
  {versionNegotiation:{mode:'auto',probe:{timeoutMs:10000}}});
const transport=new StreamableHTTPClientTransport(endpoint,{
  requestInit:{headers:token?{Authorization:bearer(dir,true)}:{},redirect:'error'}
});
try{
  await client.connect(transport);
  const info=client.getServerVersion();
  assert.equal(info?.name,'ClassicMCP');
  assert.equal(info.title,'Classic MCP');
  assert.equal(info.version,'0.4.9');
  const {tools}=await client.listTools();
  assert.equal(tools.length,57);
  assert.equal(new Set(tools.map(t=>t.name)).size,57);
  assert.ok(tools.every(t=>!t.name.startsWith('classic_mac_')));
  for(const name of ['list_extensions','list_control_panels','list_scripting_additions','list_fonts']){
    const tool=tools.find(t=>t.name===name);
    assert.ok(tool.annotations.readOnlyHint && !tool.annotations.destructiveHint);
    const schema=tool.inputSchema;
    assert.deepEqual(schema.required,[]);
    assert.deepEqual(Object.keys(schema.properties),['name','detailed','offset','limit']);
    assert.equal(schema.additionalProperties,false);
    assert.deepEqual(schema.properties.detailed,{type:'boolean',default:false});
    assert.equal(schema.properties.name.maxLength,name==='list_fonts'?255:31);
    assert.equal(schema.properties.limit.maximum,32);
  }
  for(const name of ['get_front_state','click_control','get_dialog_text','wait_for_process','wait_for_file',
          'wait_for_screen_change','get_menu_state','get_application_info','get_file_info',
          'list_resources','get_resource','edit_text','compare_files']){
    const tool=tools.find(t=>t.name===name);
    const changes=name==='edit_text'||name==='click_control';
    assert.equal(tool.annotations.readOnlyHint,!changes);
    assert.equal(tool.annotations.destructiveHint,changes);
    assert.equal(tool.inputSchema.additionalProperties,false);
  }
  const screen=tools.find(t=>t.name==='screenshot').inputSchema;
  assert.deepEqual(screen.properties.color.enum,['rgb','mono','indexed']);
  assert.deepEqual(screen.required,[]);
  assert.equal(screen.properties.max_width.maximum,4096);
  assert.equal(screen.properties.max_width.minimum,1);
  assert.ok(tools.every(t=>!('target' in t.inputSchema.properties)));
  assert.ok(tools.some(t=>t.name==='get_status'));
  const script=tools.find(t=>t.name==='execute_applescript');
  assert.equal(script.annotations.destructiveHint,true);
  assert.equal(script.annotations.readOnlyHint,false);
  assert.deepEqual(script.inputSchema.required,['source']);
  assert.equal(script.inputSchema.properties.source.maxLength,8192);
  assert.equal(script.inputSchema.properties.timeout_ms.maximum,10000);
  const dict=tools.find(t=>t.name==='get_script_dictionary');
  assert.equal(dict.annotations.readOnlyHint,true);
  assert.deepEqual(dict.inputSchema.oneOf,[{required:['path']},{required:['app']}]);
  const network=tools.find(t=>t.name==='get_network_info');
  assert.equal(network.annotations.readOnlyHint,true);
  assert.equal(network.annotations.destructiveHint,false);
  assert.deepEqual(Object.keys(network.inputSchema.properties),[]);
  assert.equal(network.inputSchema.additionalProperties,false);
  const volume=tools.find(t=>t.name==='wait_for_volume');
  assert.equal(volume.annotations.readOnlyHint,true);
  assert.equal(volume.annotations.destructiveHint,false);
  const {state,timeout_ms,previous_names}=volume.inputSchema.properties;
  assert.deepEqual(state.enum,['mounted','unmounted']);
  assert.equal(state.default,'mounted');
  assert.equal(timeout_ms.default,10000);
  assert.equal(timeout_ms.maximum,10000);
  assert.equal(previous_names.maxItems,128);
  const readme=readFileSync(new URL('../README.md',import.meta.url),'utf8');
  const catalog=[...readme.matchAll(/^\| `([a-z_]+)` \|/gm)].map(row=>row[1]);
  assert.deepEqual(catalog.sort(),tools.map(t=>t.name).sort(),'README vs tools/list');
  const response=await client.callTool({name:'ping',arguments:{}});
  assert.equal(response.content[0].text,'pong');
  console.log('PASS',mode,'stock SDK transport, no client certificate, README matches 57 tools and pong');
}finally{await client.close();}
