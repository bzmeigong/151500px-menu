const assert=require('node:assert/strict');
const fs=require('node:fs');
const {createGradientMapProbe}=require('../uxp/offline-probe/src/gradient-map-probe.js');

function fixture() {
  const session='1712345678901-static',token='synthetic';
  const binding={document_id:55,fixture_id:'f'.repeat(32),grant_id:'a'.repeat(32),history_id:28,
    layer_id:7,original_document_id:63,original_history_id:62,original_layer_id:3,source_layer_id:6};
  const request={expires_at_ms:Date.now()+5000,gradient_map_probe:binding,id:'0'.repeat(32),operation:'inspect',session,token};
  const marker={binding:{...binding},expires_at_ms:Date.now()+20000,schema:1,session};
  const layer={id:7,kind:'gradientMap'},base={id:6,kind:'normal'};
  const document={id:55,name:'wf6-rgb-ramp-'+binding.fixture_id+'.png',width:96,height:32,mode:'rgb',bitsPerChannel:8,
    layers:[layer,base],activeLayers:[layer],activeHistoryState:{id:28}};
  const original={id:63,activeLayers:[{id:3}],activeHistoryState:{id:62}};
  let read=0,calls=0,arm=marker,onRead=null;
  const folder={getEntry:async name=>{
    assert.equal(name,'gradient-map-inspect-arm.json');
    read++;
    if(!arm)throw Error('missing');
    return {read:async()=>JSON.stringify(arm)};
  }};
  const buffer=Uint8Array.from([0,3,0,0,71,99,108,115,255,128,0]);
  const alteration={_obj:'gradientMapClass',legacyContentData:buffer.buffer};
  const row={layerID:7,adjustment:[alteration]};
  const ps={app:{documents:[original,document],activeDocument:document},
    constants:{LayerKind:{GRADIENTMAP:'gradientMap'},DocumentMode:{RGB:'rgb'},BitsPerChannelType:{EIGHT:8}},
    core:{executeAsModal:()=>assert.fail('Gradient Map read must not run modally')},
    action:{batchPlay:async (commands,options)=>{
      calls++;
      assert.deepEqual(options,{});
      assert.deepEqual(commands,[{_obj:'get',_target:[{_ref:'layer',_id:7},{_ref:'document',_id:55}],
        _options:{dialogOptions:'dontDisplay'}}]);
      if(onRead)await onRead();
      return [row];
    }}};
  const probe=createGradientMapProbe(ps,'24.0.1',session,token);
  return {request,marker,document,original,ps,row,alteration,buffer,probe,folder,read:()=>probe.read(folder,request),
    setupArm:value=>arm=value,batchCalls:()=>calls,markerReads:()=>read,beforeReply:callback=>onRead=callback};
}

async function main() {
  let f=fixture();
  assert.equal(f.probe.accepts(f.request),true);
  for(const invalid of [{operation:'set_label'},{operation:'capture'},{token:'wrong'},{session:'old'},
    {id:'unbounded'},{stability_run:'unused'},{clipboard_smart_copy:{}},
    {gradient_map_probe:{...f.request.gradient_map_probe,source_layer_id:7}}])
    assert.equal(f.probe.accepts({...f.request,...invalid}),false);
  assert.equal(createGradientMapProbe(f.ps,'24.2.0',f.request.session,f.request.token).accepts(f.request),false);
  assert.equal(f.markerReads(),0);
  f.setupArm(null);
  await assert.rejects(f.read(),/not armed/);
  assert.equal(f.batchCalls(),0);
  f.setupArm(f.marker);
  const reply=await f.read();
  assert.deepEqual(reply,{target:f.request.gradient_map_probe,adjustment_count:1,descriptor:'gradientMapClass',
    descriptor_keys:['_obj','legacyContentData'],legacy_content:{type:'ArrayBuffer',state:'bytes',byte_length:11,
      hex:'0003000047636c73ff8000'}});
  await assert.rejects(f.read(),/already consumed/);
  assert.equal(f.batchCalls(),1);

  for(const change of [state=>state.document.name='unowned.png',state=>state.document.activeLayers.push({id:6}),
    state=>state.document.activeHistoryState.id++,state=>state.original.activeHistoryState.id++,
    state=>state.original.activeLayers[0].id++,state=>state.ps.app.documents.push({id:99}),
    state=>state.document.layers[1].id++,state=>state.document.activeLayers[0].kind='normal',
    state=>state.marker.binding.history_id++,state=>state.marker.expires_at_ms=Date.now()+1000,
    state=>state.request.expires_at_ms=0]) {
    f=fixture();change(f);
    await assert.rejects(f.read(),/not armed|no longer matches/);
    assert.equal(f.batchCalls(),0);
  }

  for(const change of [state=>state.document.activeHistoryState.id++,state=>state.original.activeHistoryState.id++,
    state=>state.setupArm(null),state=>state.marker.expires_at_ms--]) {
    f=fixture();f.beforeReply(()=>change(f));
    await assert.rejects(f.read(),/not armed|no longer matches|changed during read/);
    assert.equal(f.batchCalls(),1);
  }

  f=fixture();f.alteration.legacyContentData=new DataView(f.buffer.buffer,4,4);
  assert.deepEqual((await f.read()).legacy_content,{type:'DataView',state:'bytes',byte_length:4,hex:'47636c73'});
  f=fixture();f.alteration.legacyContentData={_raw:'untrusted text'};
  assert.deepEqual((await f.read()).legacy_content,{type:'object',state:'unsupported',keys:['_raw']});
  f=fixture();f.alteration.legacyContentData=new ArrayBuffer(8193);
  assert.deepEqual((await f.read()).legacy_content,{type:'ArrayBuffer',state:'length-out-of-range',byte_length:8193});
  f=fixture();delete f.alteration.legacyContentData;
  assert.deepEqual((await f.read()).legacy_content,{type:'missing',state:'unavailable'});
  f=fixture();delete f.row.adjustment;
  assert.deepEqual(await f.read(),{target:f.request.gradient_map_probe,adjustment_count:null,descriptor:'unavailable'});
  f=fixture();f.row.layerID=8;
  await assert.rejects(f.read(),/descriptor identity/);

  const main=fs.readFileSync(require.resolve('../uxp/offline-probe/main.js'),'utf8');
  assert.match(main,/if\(command\.gradient_map_probe!==undefined && !mapProbe\(\)\.accepts\(command\)\)return null/);
  assert.match(main,/else if\(request\.operation==='inspect'&&request\.gradient_map_probe!==undefined\)\s*response\.gradient_map_probe=await mapProbe\(\)\.read\(folder,request\)/);
  console.log('Gradient Map read-only envelope, opt-in grant, isolated identity, native get and RAWTYPE telemetry verified offline');
}

main().catch(error=>{console.error(error);process.exitCode=1;});
