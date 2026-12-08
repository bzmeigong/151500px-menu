'use strict';

const assert = require('node:assert/strict');
const test = require('node:test');
const map = require('../uxp/offline-probe/src/shape-gradient.js').gradientMap;
const {readGradientMapData, patchGradientMapData} = map;

// Raw bytes from the isolated RGB custom adjustment read by Photoshop 24.0.1.
// The COM evidence names the field adjustment[0].legacyContentData.
const CAPTURE = '0003000047636c73000000180057004600360020005200470042002000730079006e007400680065007400690063002000700072006f00620065000000020000000000000032000016162c2c60600000000000001000000000320000f4f3d8d78a89000000000002000000000000003200ff000010000000003200ff0002100000200000050f31a800000000000008000003000000000000000080008000800080000000';
const sample = () => Uint8Array.from(Buffer.from(CAPTURE, 'hex'));
const payload = (offset, value) => { const bytes = sample(); bytes[offset] = value; return bytes; };

test('decodes the captured v3 RGB map without rounding away native 16-bit values', () => {
  const bytes = sample();
  const data = readGradientMapData(bytes);
  assert.equal(data.name, 'WF6 RGB synthetic probe');
  assert.equal(data.method, 'classic');
  assert.equal(data.reverse, false);
  assert.equal(data.dither, false);
  assert.deepEqual(data.stops, [
    {location: 0, midpoint: 50, rgb: [22, 44, 96], source: 'userStop'},
    {location: 4096, midpoint: 50, rgb: [0xf4f3 / 257, 0xd8d7 / 257, 0x8a89 / 257], source: 'userStop'}
  ]);
  assert.deepEqual(data.opacity_stops, [
    {location: 0, midpoint: 50, opacity: 100},
    {location: 4096, midpoint: 50, opacity: 100}
  ]);
  assert.deepEqual(readGradientMapData(bytes.buffer), data);
  assert.deepEqual(patchGradientMapData(bytes, data.stops), bytes);
});

test('changes only the target fields, retaining opaque expansion and sliced buffers', () => {
  const capture = sample();
  capture[134] = 0x8a; // A different legacy seed byte must survive exactly.
  capture[162] = 0x34;
  const surrounding = new Uint8Array(capture.length + 14).fill(0xb1);
  surrounding.set(capture, 9);
  const view = surrounding.subarray(9, 9 + capture.length);
  const decoded = readGradientMapData(view);
  const stops = [
    {location: 1024, rgb: [31, 99.5, 255]},
    decoded.stops[1]
  ];
  const patched = patchGradientMapData(view, stops);
  const expected = Uint8Array.from(capture);
  expected.set([0, 0, 4, 0], 62);
  expected.set([0x1f, 0x1f, 0x63, 0xe4, 0xff, 0xff], 72);
  assert.deepEqual(patched, expected);
  assert.deepEqual(view, capture);
  assert.equal(surrounding[0], 0xb1);
  assert.equal(surrounding.at(-1), 0xb1);
  const actual = readGradientMapData(patched);
  assert.deepEqual(actual.stops[0], {
    location: 1024, midpoint: 50, rgb: [31, 0x63e4 / 257, 255], source: 'userStop'
  });
  assert.deepEqual(actual.stops[1], decoded.stops[1]);
  assert.deepEqual(actual.opacity_stops, decoded.opacity_stops);
});

test('refuses unknown types, color spaces, noise, inconsistent counts, and truncation', () => {
  for (const data of [
    'invalid', new Uint8Array(new SharedArrayBuffer(164)), sample().subarray(0, 163), sample().subarray(0, 80),
    new Uint8Array([...sample(), 0]), payload(1, 1), payload(4, 0x43),
    payload(2, 2), payload(8, 1), payload(59, 1), payload(61, 33),
    payload(71, 2), payload(81, 2), payload(69, 101), payload(87, 0xff),
    payload(103, 0), payload(112, 1), payload(125, 3), payload(129, 34),
    payload(131, 1), payload(145, 4)
  ]) {
    assert.throws(() => readGradientMapData(data));
    assert.throws(() => patchGradientMapData(data, []));
  }
});

test('refuses edits that require rebuilding or reinterpreting the block', () => {
  const bytes = sample();
  const stops = readGradientMapData(bytes).stops;
  for (const edits of [
    [], [...stops, stops[1]], [null, stops[1]],
    [{...stops[0], midpoint: 48}, stops[1]], [{...stops[0], source: 'backgroundColor'}, stops[1]],
    [{...stops[0], opacity: 25}, stops[1]], [{...stops[0], location: 1.1}, stops[1]],
    [{...stops[0], location: 4096}, {...stops[1], location: 10}],
    [{...stops[0], rgb: [1, NaN, 3]}, stops[1]], [{...stops[0], rgb: [1, 256, 3]}, stops[1]],
    [{...stops[0], rgb: [1, , 3]}, stops[1]]
  ]) assert.throws(() => patchGradientMapData(bytes, edits), RangeError);
  assert.equal(Buffer.from(bytes).toString('hex'), CAPTURE);
});

const target={session:'same-session',document_id:5,active_layer_id:8,layer_ids:[8]};
const snapshot=(raw=sample(),binding=target,history=30)=>map.capture({layerID:binding.active_layer_id,adjustment:[
  {_obj:'gradientMapClass',legacyContentData:raw}
]},binding,history);
const withRed=(state,red)=>({...state.gradient,stops:[{...state.gradient.stops[0],rgb:[red,44,96]},state.gradient.stops[1]]});

test('exposes editor paint without editable raw bytes and produces only structured ordinal Set',()=>{
  const raw=sample(),first=snapshot(raw);
  assert.equal(first.editable,true);
  assert.deepEqual(first.gradient.options,{reverse:false,dither:false,smoothness:4096});
  assert.deepEqual(Object.keys(first).sort(),['editable','gradient','history_id','target']);
  raw[135]^=8;
  assert.equal(map.sameSnapshot(first,snapshot()),true);
  assert.equal(map.plan(first,first.gradient),null);
  const value=withRed(first,220),plan=map.plan(first,value),descriptor=map.descriptor(plan);
  assert.deepEqual(descriptor._target,[{_ref:'adjustmentLayer',_enum:'ordinal',_value:'targetEnum'}]);
  assert.equal(descriptor.to.gradient.randomSeed,0x050F31A8);
  assert.equal(descriptor.to.gradient.colors[0].color.red,220);
  assert.deepEqual(descriptor.to.gradient.colors[1].color,{_obj:'RGBColor',red:244,grain:216,blue:138});
  assert.equal(descriptor.to.gradient.interfaceIconFrameDimmed,4096);
  assert.deepEqual(descriptor.to.gradient.transparency,[0,4096].map(location=>
    ({_obj:'transferSpec',location,midpoint:50,opacity:{_unit:'percentUnit',_value:100}})));
  assert.equal(descriptor.to.legacyContentData,undefined);
  descriptor.to.gradient.randomSeed=1;
  assert.equal(map.descriptor(plan).to.gradient.randomSeed,0x050F31A8);
  assert.throws(()=>map.plan({...first},value),/not owned/);
  assert.throws(()=>map.descriptor({...plan}),/not built/);
  const wide=snapshot(payload(2,1));
  assert.equal(wide.gradient.options.reverse,true);
  assert.equal(wide.editable,false);
  assert.throws(()=>map.plan(wide,withRed(wide,220)),/not supported/);
});

test('only requested raw RGB words may vary and native adjacent down-rounding is accepted',()=>{
  const first=snapshot(),plan=map.plan(first,withRed(first,220));
  const actual=sample();actual.set([0xdc,0xdb],72);
  assert.equal(map.verified(plan,snapshot(actual,target,31)),true);
  actual[73]++;
  assert.equal(map.verified(plan,snapshot(actual,target,31)),true);
  for(const [offset,value] of [[73,0xda],[73,0xdd],[75,0x2d],[84,0x0f],[135,0x41],[123,0xfe],[162,1]]){
    const wrong=Uint8Array.from(actual);wrong[offset]=value;
    assert.equal(map.verified(plan,snapshot(wrong,target,31)),false);
  }
  assert.equal(map.verified(plan,snapshot(actual,{...target,document_id:17},31)),false);
  assert.equal(map.sameSnapshot(first,snapshot(sample(),target,31)),false);
  assert.throws(()=>snapshot(sample(),{...target,layer_ids:[8,9]}));
  assert.throws(()=>snapshot(payload(78,1)),/color space/);
  assert.throws(()=>map.plan(first,{...first.gradient,opacity_stops:[{...first.gradient.opacity_stops[0],opacity:99},first.gradient.opacity_stops[1]]}));
  assert.throws(()=>map.plan(first,{...first.gradient,options:{...first.gradient.options,dither:true}}));
  assert.throws(()=>map.plan(first,withRed(first,220.5)),/8-bit/);
});

function host() {
  let raw=sample(),history={id:30},states=[{id:29},history],writes=0,modal=0,rollback=0;
  const layer={id:8,kind:'map',name:'Map'},doc={id:5,mode:'RGB',bitsPerChannel:8,colorProfileName:'sRGB',
    name:'Fixture',layers:[layer],activeLayers:[layer],get historyStates(){return states;},get activeHistoryState(){return history;}};
  const scenario={badColor:false,badNative:false,badRollback:false,modalExitLost:false,afterRead:null};
  const ps={app:{activeDocument:doc},constants:{LayerKind:{GRADIENTMAP:'map'},DocumentMode:{RGB:'RGB'},BitsPerChannelType:{EIGHT:8}},
    action:{batchPlay:async commands=>{
      if(commands[0]._obj==='set'){
        writes++;
        assert.deepEqual(commands[0]._target,[{_ref:'adjustmentLayer',_enum:'ordinal',_value:'targetEnum'}]);
        assert.equal(commands[0].to.gradient.randomSeed,0x050f31a8);
        raw.set([0xdc,0xdb],72);if(scenario.badColor)raw[135]^=4;
        return [{}];
      }
      if(commands.length===3)return [{documentID:5},{targetLayersIDs:[{_ref:'layer',_id:scenario.badNative?7:8}]},{layerID:8}];
      assert.deepEqual(commands[0]._target,[{_ref:'layer',_id:8},{_ref:'document',_id:5}]);
      scenario.afterRead?.();
      return [{layerID:8,adjustment:[{_obj:'gradientMapClass',legacyContentData:raw.buffer}]}];
    }},core:{executeAsModal:async run=>{
      modal++;
      const original=Uint8Array.from(raw);
      const result=await run({isCancelled:false,hostControl:{suspendHistory:async()=>1,resumeHistory:async(_,commit)=>{
        if(commit){history={id:31};states=[...states,history];}
        else {rollback++;if(!scenario.badRollback)raw=original;}
      }}});
      if(scenario.modalExitLost)throw Error('unconfirmed modal exit');
      return result;
    }}};
  return {app:map.create(ps,target.session,'24.0.1'),doc,layer,scenario,counts:()=>({writes,modal,rollback}),raw:()=>raw};
}
function request(before,red=220) {
  return {command:'gradient.map',expires_at_ms:Date.now()+5000,id:'a'.repeat(32),operation:'set_label',session:target.session,
    target,token:'test-only',gradient_map:{baseline:before.gradient,gradient:withRed(before,red),revision:before.revision,
      history_id:before.history_id}};
}

test('production draft consumes one real cached baseline and verifies ordinal Set and single history',async()=>{
  const {app,counts}=host(),before=await app.observe(target);
  assert.match(before.revision,/^map-[0-9a-f]{32}$/);
  assert.equal(before.available,true);
  assert.deepEqual(before.target,target);
  assert.equal(before.history_id,30);
  assert.equal(JSON.stringify(before).includes('legacyContentData'),false);
  const command=request(before);
  assert.equal(app.accepts(command),true);
  assert.equal(app.accepts({...command,gradient_map:{...command.gradient_map,legacyContentData:CAPTURE}}),false);
  const receipt=await app.apply(command);
  assert.deepEqual(receipt,{verified:true,target,revision:before.revision,before_history:30,before_count:2,
    gradient:withRed(before,0xdcdb/257),after_history:31,after_count:3,previous_history:30});
  await assert.rejects(app.apply(command),error=>error.notExecuted===true);
  assert.deepEqual(counts(),{writes:1,modal:1,rollback:0});
});

test('the read used before opening refuses changed or locked selections without entering a write scope',async()=>{
  const changes=[
    ({doc})=>{doc.id=6;},
    ({doc})=>{doc.activeLayers=[{id:7,kind:'map'}];},
    ({doc,layer})=>{doc.activeLayers=[layer,{id:7,kind:'map'}];},
    ({layer})=>{layer.kind='pixel';},
    ({layer})=>{layer.locked=true;},
    ({layer})=>{layer.parent={id:4,allLocked:true};},
    ({layer,scenario})=>{scenario.afterRead=()=>{layer.parent={id:4,locked:true};};},
  ];
  for(const change of changes){
    const fixture=host();
    change(fixture);
    assert.deepEqual(await fixture.app.observe(target),{available:false});
    assert.deepEqual(fixture.counts(),{writes:0,modal:0,rollback:0});
  }
});

test('missing drafts, inaccurate baseline and changed RAW state never submit Set',async()=>{
  const {app,counts,raw}=host(),old=await app.observe(target);
  for(let i=0;i<8;i++)await app.observe(target);
  await assert.rejects(app.apply(request(old)),error=>error.notExecuted===true);
  const current=await app.observe(target),command=request(current);
  command.gradient_map.baseline=withRed(current,25);
  await assert.rejects(app.apply(command),error=>error.notExecuted===true);
  raw()[135]^=1;
  await assert.rejects(app.apply(request(current)),error=>error.notExecuted===true);
  assert.deepEqual(counts(),{writes:0,modal:1,rollback:0});
});

test('native mismatch and bad readback roll back exactly; uncertain modal or restore stays unknown',async()=>{
  for(const fault of ['badNative','badColor','badRollback','modalExitLost']){
    const {app,counts,scenario}=host(),before=await app.observe(target);
    scenario[fault]=true;
    if(fault==='badRollback')scenario.badColor=true;
    if(fault==='badNative' || fault==='badColor'){
      const receipt=await app.apply(request(before));
      assert.deepEqual(receipt,{verified:true,target,revision:before.revision,before_history:30,before_count:2,
        rollback_verified:true,gradient:before.gradient,after_history:30,after_count:2});
    }else await assert.rejects(app.apply(request(before)),error=>error.resultUnknown===true);
    assert.deepEqual(counts(),{writes:fault==='badNative'?0:1,modal:1,rollback:fault==='modalExitLost'?0:1});
  }
});
