// Stock MCP SDK fetch, certificate verification and requestInit headers.
// Only the test process's DNS resolver is replaced. Never reach the LAN.
import assert from 'node:assert/strict';
import {appVersion,checkCatalog} from './classic-release.mjs';
import {createRequire, syncBuiltinESMExports} from 'node:module';
import dns from 'node:dns';
import {labProfile} from './classic-profile.mjs';
import {bearer,route,modeOptions} from './classic-client.mjs';
const dir=labProfile();
const {endpoint,encrypted,token,mode}=modeOptions(true);
if(encrypted) assert.equal(process.env.NODE_EXTRA_CA_CERTS,dir+'/ca.crt');
dns.lookup=route('127.0.0.1',true);
syncBuiltinESMExports();
const require=createRequire(new URL('../scratch/sdk/package.json',import.meta.url));
const {Client,StreamableHTTPClientTransport}=require('@modelcontextprotocol/client');
const client=new Client({name:'sprout-sdk',version:'1.0.0'},
  {versionNegotiation:{mode:'auto',probe:{timeoutMs:10000}}});
const transport=new StreamableHTTPClientTransport(endpoint,{
  requestInit:{headers:token?{Authorization:bearer(dir,true)}:{},redirect:'error'}
});
try{
  await client.connect(transport);
  const info=client.getServerVersion();
  assert.equal(info?.name,'Sprout');
  assert.equal(info.title,'Sprout');
  assert.equal(info.version,appVersion);
  const {tools}=await client.listTools();
  checkCatalog(tools);
  const catalog=new Map(tools.map(t=>[t.name,t]));
  const external=['menu_select','mouse_move','click','mouse_drag','key_press','type_text',
    'launch_app','activate_app','quit_app','send_appleevent','open_document','execute_applescript','click_control'];
  for(const {name,annotations:a,inputSchema:schema} of tools){
    const after=schema.properties.then;
    if(external.includes(name) && name!=='execute_applescript'){
      assert.deepEqual(after.enum,['none','front_state','screenshot'],name);
      assert.equal(after.default,'none');
      assert.ok(!schema.required?.includes('then'));
    }else assert.equal(after,undefined,name);
    assert.equal(a.openWorldHint,external.includes(name),name);
    if(a.readOnlyHint)assert.ok(!a.destructiveHint&&!a.openWorldHint,name);
    if(['launch_app','open_document','execute_applescript'].includes(name))assert.equal(a.destructiveHint,true);
  }
  assert.equal(catalog.get('set_clipboard').annotations.idempotentHint,true);
  for(const [name,field,pattern] of [
    ['screenshot','since',/signature/i],['screenshot','step',/pixel/],
    ['wait_for_screen_change','max_width',/width/],['wait_for_file','stable_ms',/timeout_ms/],
    ['wait_for_volume','previous_names',/get_volumes/],['upload_file','total',/decoded/],
    ['download_file','offset',/byte/i],['list_resources','offset',/entry/i]
  ])assert.match(catalog.get(name).inputSchema.properties[field].description,pattern);
  console.log('PASS',mode,'MCP annotations for all 57 tools and field descriptions');
  for(const name of ['list_extensions','list_control_panels','list_scripting_additions','list_fonts']){
    const tool=tools.find(t=>t.name===name);
    assert.ok(tool.annotations.readOnlyHint && !tool.annotations.destructiveHint);
    const schema=tool.inputSchema;
    assert.deepEqual(schema.required,[]);
    assert.deepEqual(Object.keys(schema.properties),['name','detailed','offset','limit']);
    assert.equal(schema.additionalProperties,false);
    assert.equal(schema.properties.detailed.type,'boolean');
    assert.equal(schema.properties.detailed.default,false);
    assert.match(schema.properties.detailed.description,/metadata/);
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
  const response=await client.callTool({name:'ping',arguments:{}});
  assert.equal(response.content[0].text,'pong');
  console.log('PASS',mode,'stock SDK transport, no client certificate, README matches',tools.length,'tools and pong');
}finally{await client.close();}
